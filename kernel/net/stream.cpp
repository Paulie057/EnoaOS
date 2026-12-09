// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "stream.h"
#include "network.h"
#include "../fs/vfs.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../mm/heap.h"
#include "../sched/sched.h"
#include "../sched/timer.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "lwip/tcp.h"

namespace net {

struct Stream {
    tcp_pcb* pcb;
    enum State { Resolving, Connecting, Open, Closed, Failed } state;
    uint8_t  ring[65536];          // received bytes not yet consumed
    size_t   head, tail;           // ring[tail..head)
    ip_addr_t ip;
    uint16_t port;
    bool     resolved;
    const char* error;
    net::Err code;
};

}

namespace {

using net::Stream;

size_t used(const Stream* s) { return s->head - s->tail; }

void fail(Stream* s, const char* why, net::Err code) {
    if (s->state != Stream::Failed) { s->error = why; s->code = code; }
    s->state = Stream::Failed;
}

err_t on_recv(void* arg, tcp_pcb* pcb, pbuf* p, err_t) {
    auto* s = (Stream*)arg;
    if (!p) { s->state = Stream::Closed; return ERR_OK; }
    if (p->tot_len > sizeof(s->ring) - used(s)) return ERR_MEM;     // lwIP keeps it and retries later
    for (pbuf* q = p; q; q = q->next) {
        auto* b = (const uint8_t*)q->payload;
        for (uint16_t i = 0; i < q->len; i++) s->ring[(s->head++) % sizeof(s->ring)] = b[i];
    }
    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

void on_err(void* arg, err_t) {
    auto* s = (Stream*)arg;
    s->pcb = nullptr;                                     // lwIP already freed it
    if (s->state == Stream::Connecting) fail(s, "server odmitl spojeni", net::REFUSED);   // RST to our SYN
    else fail(s, "spojeni bylo preruseno", net::RESET);
}

err_t on_connected(void* arg, tcp_pcb*, err_t err) {
    auto* s = (Stream*)arg;
    if (err != ERR_OK) { fail(s, "server odmitl spojeni", net::REFUSED); return err; }
    s->state = Stream::Open;
    return ERR_OK;
}

void start_connect(Stream* s) {
    s->pcb = tcp_new();
    if (!s->pcb) { fail(s, "nedostatek pameti pro spojeni", net::NOMEM); return; }
    tcp_arg(s->pcb, s);
    tcp_recv(s->pcb, on_recv);
    tcp_err(s->pcb, on_err);
    s->state = Stream::Connecting;
    if (tcp_connect(s->pcb, &s->ip, s->port, on_connected) != ERR_OK) {
        tcp_abort(s->pcb); s->pcb = nullptr;
        fail(s, "spojeni nelze zahajit", net::REFUSED);
    }
}

void on_dns(const char*, const ip_addr_t* ip, void* arg) {
    auto* s = (Stream*)arg;
    if (s->state != Stream::Resolving) return;
    if (!ip) { fail(s, "DNS nenaslo adresu serveru", net::DNS); return; }
    s->ip = *ip;
    start_connect(s);
}

// "a.b.c.d name [name...]" lines; '#' comments
bool same_host(const char* a, const char* b) {
    size_t n = strlen(a), m = strlen(b);
    if (n && a[n-1] == '.') --n;
    if (m && b[m-1] == '.') --m;
    return n == m && !lwip_strnicmp(a, b, n);
}

bool hosts_lookup(const char* host, ip_addr_t* out) {
    if (same_host(host, "localhost")) { ip_addr_set_loopback(0, out); return true; }
    // One project hostname per line. This table always wins over hosts and DNS.
    uint8_t* names; uint64_t bytes;
    if (vfs::read_all("/etc/studio.domains", &names, &bytes)) {
        bool hit = false;
        for (size_t i = 0; i < bytes && !hit;) {
            size_t start = i;
            while (i < bytes && names[i] != '\n') ++i;
            size_t n = i-start;
            if (n && names[start+n-1]=='\r') --n;
            if (n && n < 128) {
                char entry[128]; memcpy(entry, names+start, n); entry[n]=0;
                hit = same_host(entry, host);
            }
            ++i;
        }
        kfree(names);
        if (hit) { ip_addr_set_loopback(0,out); return true; }
    }
    uint8_t* data; uint64_t size;
    if (!vfs::read_all("/etc/hosts", &data, &size)) return false;
    char* text = (char*)kmalloc(size + 1);
    memcpy(text, data, size); text[size] = 0; kfree(data);
    bool found = false;
    for (char* line = text; *line && !found;) {
        char* end = line; while (*end && *end != '\n') end++;
        char saved = *end; *end = 0;
        char* hash = line; while (*hash && *hash != '#') hash++; *hash = 0;
        char* p = line; while (*p == ' ' || *p == '\t') p++;
        char addr[16]; int n = 0;
        while (*p && *p != ' ' && *p != '\t' && n < 15) addr[n++] = *p++;
        addr[n] = 0;
        while (*p) {
            while (*p == ' ' || *p == '\t' || *p == '\r') p++;
            char* name = p; while (*p && *p != ' ' && *p != '\t' && *p != '\r') p++;
            char c = *p; *p = 0;
            bool match = *name && same_host(name, host);
            *p = c;
            if (match && ipaddr_aton(addr, out)) { found = true; break; }
        }
        *end = saved;
        line = *end ? end + 1 : end;
    }
    kfree(text);
    return found;
}

bool wait_until(Stream* s, uint64_t deadline, bool (*done)(Stream*)) {
    for (;;) {
        {
            IrqGuard g;
            if (done(s)) return true;
            if (s->state == Stream::Failed) return false;
        }
        if (timer::uptime_ms() >= deadline) return false;
        sched::sleep_ms(5);
    }
}

} // namespace

namespace net {

// Accepted connections wait here until the program calls NET_ACCEPT.
constexpr int BACKLOG = 16;
struct Listener { tcp_pcb* pcb; Stream* pending[BACKLOG]; int head, count; };

static err_t incoming(void* arg, tcp_pcb* pcb, err_t err) {
    auto* l = static_cast<Listener*>(arg);
    if (err != ERR_OK || !pcb) return err;
    if (l->count == BACKLOG) { tcp_abort(pcb); return ERR_ABRT; }
    auto* s = new Stream{};
    s->pcb = pcb; s->state = Stream::Open;
    tcp_arg(pcb, s); tcp_recv(pcb, on_recv); tcp_err(pcb, on_err);
    l->pending[(l->head + l->count++) % BACKLOG] = s;
    return ERR_OK;
}

Listener* listen_local(uint16_t port) {
    IrqGuard guard;
    auto* pcb = tcp_new();
    if (!pcb) return nullptr;
    ip_addr_t addr; ip_addr_set_loopback(0, &addr);
    auto* listening = tcp_bind(pcb, &addr, port)==ERR_OK ? tcp_listen(pcb) : nullptr;
    if (!listening) { tcp_close(pcb); return nullptr; }
    auto* l = new Listener{listening, {}, 0, 0};
    tcp_arg(listening, l); tcp_accept(listening, incoming);
    return l;
}

Stream* take_pending(Listener* l) {
    IrqGuard guard;
    if (!l->count) return nullptr;
    Stream* s = l->pending[l->head];
    l->head = (l->head + 1) % BACKLOG; l->count--;
    return s;
}

void close_listener(Listener* l) {
    IrqGuard guard;
    tcp_arg(l->pcb, nullptr); tcp_accept(l->pcb, nullptr); tcp_close(l->pcb);
    while (l->count) { close(l->pending[l->head]); l->head = (l->head + 1) % BACKLOG; l->count--; }
    delete l;
}

bool online() { return !strcmp(network::status(), "Ethernet"); }

Stream* connect(const char* host, uint16_t port, uint32_t timeout_ms, const char** error, Err* code) {
    Err why_code = DOWN;
    auto fail_out = [&](const char* why) -> Stream* { if (error) *error = why; if (code) *code = why_code; return nullptr; };
    ip_addr_t ip;
    bool local = hosts_lookup(host, &ip) || ipaddr_aton(host, &ip);
    if (!(local && ip4_addr_isloopback(ip_2_ip4(&ip))) && !online()) return fail_out("sit neni pripojena");
    auto* s = new Stream{};
    s->port = port;
    s->state = Stream::Resolving;

    {
        IrqGuard g;
        if (local) { s->ip = ip; start_connect(s); }
        else {
            err_t r = dns_gethostbyname(host, &ip, on_dns, s);
            if (r == ERR_OK) { s->ip = ip; start_connect(s); }
            else if (r != ERR_INPROGRESS) fail(s, "DNS neni dostupne", net::DNS);
        }
    }
    uint64_t deadline = timer::uptime_ms() + timeout_ms;
    if (!wait_until(s, deadline, [](Stream* x) { return x->state == Stream::Open; })) {
        const char* why = s->state == Stream::Failed ? s->error : "vyprsel cas pripojeni";
        why_code = s->state == Stream::Failed ? s->code : TIMEOUT;
        {
            IrqGuard g;
            // a DNS callback may still arrive: keep the object alive by leaking it on that rare path
            if (s->state == Stream::Resolving) { s->state = Stream::Failed; return fail_out(why); }
            if (s->pcb) { tcp_arg(s->pcb, nullptr); tcp_err(s->pcb, nullptr); tcp_recv(s->pcb, nullptr); tcp_abort(s->pcb); }
        }
        delete s;
        return fail_out(why);
    }
    return s;
}

long send(Stream* s, const void* data, size_t len, uint32_t timeout_ms) {
    auto* p = (const uint8_t*)data;
    size_t done = 0;
    uint64_t deadline = timer::uptime_ms() + timeout_ms;
    while (done < len) {
        {
            IrqGuard g;
            if (s->state != Stream::Open || !s->pcb) return -1;
            size_t room = tcp_sndbuf(s->pcb);
            if (room) {
                size_t n = len - done < room ? len - done : room;
                if (n > 0xFFFF) n = 0xFFFF;
                if (tcp_write(s->pcb, p + done, (uint16_t)n, TCP_WRITE_FLAG_COPY) == ERR_OK) {
                    tcp_output(s->pcb);
                    done += n;
                    continue;
                }
            }
        }
        if (timer::uptime_ms() >= deadline) return -1;
        sched::sleep_ms(5);
    }
    return (long)done;
}

long recv(Stream* s, void* buf, size_t len, uint32_t timeout_ms) {
    uint64_t deadline = timer::uptime_ms() + timeout_ms;
    for (;;) {
        {
            IrqGuard g;
            size_t n = used(s);
            if (n) {
                if (n > len) n = len;
                for (size_t i = 0; i < n; i++) ((uint8_t*)buf)[i] = s->ring[(s->tail++) % sizeof(s->ring)];
                return (long)n;
            }
            if (s->state == Stream::Closed) return 0;
            if (s->state == Stream::Failed) return -1;
        }
        if (timer::uptime_ms() >= deadline) return -2;
        sched::sleep_ms(2);
    }
}

namespace {
struct Lookup { volatile int state; ip_addr_t ip; };   // 0 pending, 1 found, 2 failed
void on_lookup(const char*, const ip_addr_t* ip, void* arg) {
    auto* l = (Lookup*)arg;
    if (ip) { l->ip = *ip; l->state = 1; } else l->state = 2;
}
}

bool resolve(const char* host, uint8_t out[4], uint32_t timeout_ms, const char** error, Err* code) {
    auto fail_out = [&](const char* why, Err c) { if (error) *error = why; if (code) *code = c; return false; };
    ip_addr_t ip;
    auto put = [&](const ip_addr_t& a) { uint32_t v = ip4_addr_get_u32(ip_2_ip4(&a)); memcpy(out, &v, 4); return true; };
    if (ipaddr_aton(host, &ip)) return put(ip);
    if (hosts_lookup(host, &ip)) return put(ip);
    if (!online()) return fail_out("sit neni pripojena", DOWN);
    auto* l = new Lookup{};
    {
        IrqGuard g;
        err_t r = dns_gethostbyname(host, &ip, on_lookup, l);
        if (r == ERR_OK) { delete l; return put(ip); }
        if (r != ERR_INPROGRESS) { delete l; return fail_out("DNS neni dostupne", DNS); }
    }
    uint64_t deadline = timer::uptime_ms() + timeout_ms;
    while (l->state == 0 && timer::uptime_ms() < deadline) sched::sleep_ms(5);
    IrqGuard g;
    if (l->state == 1) { ip = l->ip; delete l; return put(ip); }
    if (l->state == 2) { delete l; return fail_out("DNS nenaslo adresu", DNS); }
    return fail_out("DNS neodpovedelo vcas", TIMEOUT);   // l leaks: the callback may still come
}

void close(Stream* s) {
    if (!s) return;
    {
        IrqGuard g;
        if (s->pcb) {
            tcp_arg(s->pcb, nullptr); tcp_recv(s->pcb, nullptr); tcp_err(s->pcb, nullptr);
            if (tcp_close(s->pcb) != ERR_OK) tcp_abort(s->pcb);
            s->pcb = nullptr;
        }
    }
    delete s;
}

}
