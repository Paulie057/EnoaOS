// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "network.h"
#include "../drivers/e1000.h"
#include "../arch/x86_64/cpu.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../panic.h"
#include "../sched/sched.h"
#include "../sched/timer.h"
#include "lwip/init.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/etharp.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

extern "C" uint32_t sys_now() { return timer::uptime_ms(); }
extern "C" void enoa_lwip_assert(const char* msg) { panic("lwIP: %s",msg); }
extern "C" uint32_t enoa_net_random() {
    static uint32_t state;
    if(!state) state=uint32_t(cpu::rdtsc())|1;
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}

namespace {
netif iface;
uint8_t mac[6];
bool ready=false;
enum class Fetch { Idle, Pending, Received, Failed };
Fetch phase;
tcp_pcb* stream;
uintptr_t generation;
web::Address address;
char response[web::page_size];
size_t received;
const char* error_text;

err_t output(netif*,pbuf* buf) {
    uint8_t frame[1518];
    if(buf->tot_len>sizeof(frame)) return ERR_BUF;
    pbuf_copy_partial(buf,frame,buf->tot_len,0);
    return e1000::transmit(frame,buf->tot_len)?ERR_OK:ERR_MEM;
}
err_t setup(netif* nic) {
    nic->name[0]='e'; nic->name[1]='n'; nic->mtu=1500; nic->hwaddr_len=6;
    memcpy(nic->hwaddr,mac,6);
    nic->flags=NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHARP|NETIF_FLAG_ETHERNET;
    nic->output=etharp_output; nic->linkoutput=output;
    return ERR_OK;
}
void input(const uint8_t* frame,unsigned n) {
    auto* buf=pbuf_alloc(PBUF_RAW,n,PBUF_POOL);
    if(!buf) return;
    if(pbuf_take(buf,frame,n)!=ERR_OK || iface.input(buf,&iface)!=ERR_OK) pbuf_free(buf);
}
void worker(void*) {
    for(;;) {
        {
            IrqGuard guard;
            if(e1000::link_up()) netif_set_link_up(&iface);
            else netif_set_link_down(&iface);
            e1000::receive(input);
            sys_check_timeouts();
        }
        sched::sleep_ms(10);
    }
}
void failure(const char* msg) { phase=Fetch::Failed; error_text=msg; }
void abort_stream(const char* msg) {
    failure(msg);
    if(stream) {
        tcp_err(stream,nullptr); tcp_abort(stream); stream=nullptr;
    }
}
void tcp_error(void*,err_t) { stream=nullptr; failure("Spojení se serverem skončilo chybou."); }
err_t incoming(void*,tcp_pcb* pcb,pbuf* buf,err_t) {
    if(!buf) {
        tcp_recv(pcb,nullptr); tcp_err(pcb,nullptr); stream=nullptr; phase=Fetch::Received;
        if(tcp_close(pcb)!=ERR_OK) { tcp_abort(pcb); return ERR_ABRT; }
        return ERR_OK;
    }
    if(buf->tot_len>=sizeof(response)-received) {
        pbuf_free(buf); abort_stream("Stránka překročila limit 16 KiB."); return ERR_ABRT;
    }
    received+=pbuf_copy_partial(buf,response+received,buf->tot_len,0);
    tcp_recved(pcb,buf->tot_len); pbuf_free(buf);
    return ERR_OK;
}
err_t connected(void*,tcp_pcb* pcb,err_t) {
    char request[512], authority[144];
    if(address.port==80) ksnprintf(authority,sizeof(authority),"%s",address.host);
    else ksnprintf(authority,sizeof(authority),"%s:%u",address.host,address.port);
    int n=ksnprintf(request,sizeof(request),"GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\nAccept: text/html, text/plain\r\n\r\n",address.path,authority);
    if(n>=int(sizeof(request)) || tcp_write(pcb,request,n,TCP_WRITE_FLAG_COPY)!=ERR_OK) {
        abort_stream("Požadavek se nepodařilo odeslat."); return ERR_ABRT;
    }
    tcp_output(pcb); return ERR_OK;
}
void resolved(const char*,const ip_addr_t* ip,void* token) {
    if(uintptr_t(token)!=generation || phase!=Fetch::Pending) return;
    if(!ip) { failure("DNS nenašlo adresu serveru."); return; }
    stream=tcp_new();
    if(!stream) { failure("Nedostatek paměti pro spojení."); return; }
    tcp_recv(stream,incoming); tcp_err(stream,tcp_error);
    if(tcp_connect(stream,ip,address.port,connected)!=ERR_OK) abort_stream("Server není dostupný.");
}
}

void network::init() {
    if(!e1000::init(mac)) return;
    lwip_init(); ip4_addr_t any{};
    if(!netif_add(&iface,&any,&any,&any,nullptr,setup,ethernet_input)) return;
    netif_set_default(&iface); netif_set_up(&iface);
    if(e1000::link_up()) netif_set_link_up(&iface);
    if(dhcp_start(&iface)!=ERR_OK) return;
    ready=sched::spawn_kernel("netd",worker,nullptr)!=nullptr;
}

const char* network::status() {
    IrqGuard guard;
    if(!ready) return "Offline";
    if(!netif_is_link_up(&iface)) return "Bez kabelu";
    return dhcp_supplied_address(&iface)?"Ethernet":"DHCP";
}
void network::describe(char* out,unsigned capacity) {
    IrqGuard guard;
    if(!ready) { ksnprintf(out,capacity,"Adaptér není dostupný. Zvol ve VirtualBoxu Intel PRO/1000 MT Desktop (82540EM)."); return; }
    char ip[16],gw[16],dns[16];
    ip4addr_ntoa_r(netif_ip4_addr(&iface),ip,sizeof(ip)); ip4addr_ntoa_r(netif_ip4_gw(&iface),gw,sizeof(gw));
    ip4addr_ntoa_r(ip_2_ip4(dns_getserver(0)),dns,sizeof(dns));
    ksnprintf(out,capacity,"Intel PRO/1000 MT Desktop\nStav     %s\nIPv4     %s\nBrána    %s\nDNS      %s",status(),ip,gw,dns);
}

bool network::fetch(const char* url,web::Page& page) {
    page.count=0;
    {
        IrqGuard guard;
        phase=Fetch::Pending; received=0; ++generation;
        if(!web::parse(url,address)) failure(!strncmp(url,"https://",8)?"HTTPS vyžaduje TLS. Tato verze podporuje HTTP.":"Zadej adresu ve tvaru http://server/cesta.");
        else if(!ready || !netif_is_link_up(&iface) || !dhcp_supplied_address(&iface)) failure("Síť ještě nemá připojení a adresu IPv4.");
        else {
            ip_addr_t ip; void* token=reinterpret_cast<void*>(generation);
            err_t result=dns_gethostbyname(address.host,&ip,resolved,token);
            if(result==ERR_OK) resolved(address.host,&ip,token);
            else if(result!=ERR_INPROGRESS) failure("DNS není dostupné.");
        }
    }
    uint64_t deadline=timer::uptime_ms()+12000;
    for(;;) {
        {
            IrqGuard guard;
            if(phase==Fetch::Pending && timer::uptime_ms()>=deadline) abort_stream("Vypršel čas pro načtení stránky.");
            if(phase==Fetch::Failed) { ksnprintf(page.text,sizeof(page.text),"%s",error_text); return false; }
            if(phase==Fetch::Received) break;
        }
        sched::sleep_ms(20);
    }
    return web::decode(response,received,url,page);
}
