// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "ping.h"
#include "stream.h"
#include "../lib/mutex.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../sched/sched.h"
#include "../sched/timer.h"
#include "lwip/icmp.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip.h"
#include "lwip/prot/ip4.h"
#include "lwip/raw.h"

namespace {

constexpr uint16_t ID = 0xE05A;
constexpr int PAYLOAD = 32;

raw_pcb* pcb;
Mutex lock;                          // one echo in flight at a time
volatile uint16_t want_seq;
volatile bool got;
volatile uint8_t reply_ttl;
volatile uint64_t reply_us;
uint32_t want_ip;

uint8_t on_icmp(void*, raw_pcb*, pbuf* p, const ip_addr_t* from) {
    if (p->tot_len < sizeof(ip_hdr) + sizeof(icmp_echo_hdr)) return 0;
    ip_hdr ih; pbuf_copy_partial(p, &ih, sizeof(ih), 0);
    uint16_t hl = (uint16_t)(IPH_HL(&ih) * 4);
    icmp_echo_hdr e;
    if (pbuf_copy_partial(p, &e, sizeof(e), hl) != sizeof(e)) return 0;
    if (e.type != ICMP_ER || e.id != lwip_htons(ID) || e.seqno != lwip_htons(want_seq)) return 0;
    if (ip4_addr_get_u32(ip_2_ip4(from)) != want_ip) return 0;
    reply_ttl = IPH_TTL(&ih);
    reply_us = timer::uptime_us();
    got = true;
    pbuf_free(p);
    return 1;                        // consumed
}

}

namespace net {

int64_t ping(const uint8_t ip[4], uint16_t seq, uint32_t timeout_ms, uint8_t* ttl) {
    if (!online()) return -2;
    MutexGuard m(lock);
    uint64_t start;
    {
        IrqGuard g;
        if (!pcb) {
            pcb = raw_new(IP_PROTO_ICMP);
            if (!pcb) return -2;
            raw_recv(pcb, on_icmp, nullptr);
            raw_bind(pcb, IP_ADDR_ANY);
        }
        pbuf* p = pbuf_alloc(PBUF_IP, sizeof(icmp_echo_hdr) + PAYLOAD, PBUF_RAM);
        if (!p) return -2;
        auto* e = (icmp_echo_hdr*)p->payload;
        ICMPH_TYPE_SET(e, ICMP_ECHO);
        ICMPH_CODE_SET(e, 0);
        e->id = lwip_htons(ID);
        e->seqno = lwip_htons(seq);
        e->chksum = 0;
        auto* data = (uint8_t*)(e + 1);
        for (int i = 0; i < PAYLOAD; i++) data[i] = (uint8_t)('a' + i % 26);
        e->chksum = inet_chksum(e, (uint16_t)p->len);
        memcpy(&want_ip, ip, 4);
        want_seq = seq;
        got = false;
        ip_addr_t to; ip_addr_set_ip4_u32(&to, want_ip);
        start = timer::uptime_us();
        err_t r = raw_sendto(pcb, p, &to);
        pbuf_free(p);
        if (r != ERR_OK) return -1;
    }
    uint64_t deadline = timer::uptime_ms() + timeout_ms;
    while (!got && timer::uptime_ms() < deadline) sched::sleep_ms(1);
    IrqGuard g;
    if (!got) { want_seq = 0xFFFF; return -1; }
    if (ttl) *ttl = reply_ttl;
    return (int64_t)(reply_us - start);
}

}
