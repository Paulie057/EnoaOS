// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#include "network.h"
#include "../../common/network_pci.h"
#include "../drivers/nic.h"
#include "../drivers/pci.h"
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
#include "http.h"
#include "stream.h"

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
uint8_t hwaddr[6];
const nic::Driver* card;
bool ready=false;
bool interface_ready=false;
char response[web::page_size];

err_t output(netif*,pbuf* buf) {
    uint8_t frame[1518];
    if(buf->tot_len>sizeof(frame)) return ERR_BUF;
    pbuf_copy_partial(buf,frame,buf->tot_len,0);
    return card->transmit(frame,buf->tot_len)?ERR_OK:ERR_MEM;
}
err_t setup(netif* nic) {
    nic->name[0]='e'; nic->name[1]='n'; nic->mtu=1500; nic->hwaddr_len=6;
    memcpy(nic->hwaddr,hwaddr,6);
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
            netif_poll_all();
            if(ready) {
                bool link=card->link_up();
                if(link&&!netif_is_link_up(&iface)) netif_set_link_up(&iface);
                else if(!link&&netif_is_link_up(&iface)) netif_set_link_down(&iface);
                card->receive(input);
            }
            sys_check_timeouts();
        }
        sched::sleep_ms(2);                    // polled NICs: short interval keeps TCP throughput up
    }
}
}

void network::init() {
    card=nic::probe(hwaddr);
    lwip_init();
    ip4_addr_t any{};
    if (card && netif_add(&iface,&any,&any,&any,nullptr,setup,ethernet_input)) {
        interface_ready=true;
        netif_set_default(&iface);
        netif_set_up(&iface);
        if (card->link_up()) netif_set_link_up(&iface);
        ready = dhcp_start(&iface) == ERR_OK;
    }
    // Start polling only after both interfaces have finished initialization.
    sched::spawn_kernel("netd",worker,nullptr);
}

void network::mac(unsigned char out[6]) { memcpy(out,hwaddr,6); }

void network::info(Info& out) {
    memset(&out,0,sizeof(out));
    memcpy(out.mac,hwaddr,6);
    out.nic=card?card->model:"";
    if(!ready) return;
    IrqGuard guard;
    out.up=netif_is_link_up(&iface) && dhcp_supplied_address(&iface);
    auto put=[](uint8_t* d,const ip4_addr_t* a){ uint32_t v=ip4_addr_get_u32(a); memcpy(d,&v,4); };
    put(out.ip,netif_ip4_addr(&iface)); put(out.mask,netif_ip4_netmask(&iface)); put(out.gateway,netif_ip4_gw(&iface));
    const ip_addr_t* d=dns_getserver(0); if(d) put(out.dns,ip_2_ip4(d));
}

const char* network::status() {
    IrqGuard guard;
    switch(network_pci::state(card!=nullptr,interface_ready,ready,
                               interface_ready&&netif_is_link_up(&iface),
                               ready&&dhcp_supplied_address(&iface))) {
    case network_pci::State::NoDriver: return "Offline";
    case network_pci::State::InterfaceFailed: return "NIC chyba";
    case network_pci::State::DhcpFailed: return "DHCP chyba";
    case network_pci::State::LinkDown: return "Bez kabelu";
    case network_pci::State::Configuring: return "DHCP";
    case network_pci::State::Configured: return "Ethernet";
    }
    return "Offline";
}
void network::describe(char* out,unsigned capacity) {
    IrqGuard guard;
    if(!ready) {
        if(card) {
            ksnprintf(out,capacity,"%s\nStav     %s",card->model,status());
            return;
        }
        // name the unsupported Ethernet / Wi-Fi chips so the user can report them
        char found[96]=""; unsigned n=0;
        for(int i=0;i<pci::count();i++) {
            const auto& d=pci::get(i);
            if(d.class_code!=2) continue;
            const char* model=network_pci::modern_model(d.vendor,d.device,d.class_code,d.subclass);
            int added=ksnprintf(found+n,sizeof(found)-n,"%s%04x:%04x%s%s",n?", ":"",
                                d.vendor,d.device,model?" ":"",model?model:"");
            if(added<0 || unsigned(added)>=sizeof(found)-n) break;
            n+=unsigned(added);
        }
        ksnprintf(out,capacity,"Síťový adaptér není podporován%s%s%s. Podporované: Intel PRO/1000, 82574L, I217/I218/I219, Realtek RTL8111/8168/8169, AMD PCnet. Wi-Fi zatím ne.",
                  found[0]?" (PCI ":"",found[0]?found:"",found[0]?")":"");
        return;
    }
    char ip[16],gw[16],dns[16];
    ip4addr_ntoa_r(netif_ip4_addr(&iface),ip,sizeof(ip)); ip4addr_ntoa_r(netif_ip4_gw(&iface),gw,sizeof(gw));
    ip4addr_ntoa_r(ip_2_ip4(dns_getserver(0)),dns,sizeof(dns));
    ksnprintf(out,capacity,"%s\nStav     %s\nIPv4     %s\nBrána    %s\nDNS      %s",card->model,status(),ip,gw,dns);
}

bool network::fetch(const char* url,web::Page& page) {
    page.count=0;
    web::Address address{};
    if(!web::parse(url,address)) {
        ksnprintf(page.text,sizeof(page.text),"Zadej adresu ve tvaru http://server/cesta nebo https://server/cesta.");
        return false;
    }

    size_t got=0; char error[160];
    if(!http::exchange("GET",address,nullptr,nullptr,0,response,sizeof(response),&got,error,sizeof(error))) {
        ksnprintf(page.text,sizeof(page.text),"Stránku nelze načíst: %s",error);
        return false;
    }
    return web::decode(response,got,url,page);
}
