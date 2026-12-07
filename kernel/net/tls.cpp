// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "tls.h"
#include "stream.h"
#include "../drivers/rtc.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
extern "C" {
#include "bearssl.h"
}

namespace tls {
struct Conn {
    net::Stream* stream;
    uint32_t timeout;
    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    br_sslio_context io;
    unsigned char buf[BR_SSL_BUFSIZE_BIDI];
};
}

namespace {

// ---------------------------------------------------------------- trust store
br_x509_trust_anchor* anchors;
size_t anchor_count, anchor_cap;
bool loaded;
Mutex trust_lock;

struct Bytes { uint8_t* data; size_t len, cap; };
void append(Bytes& b, const void* p, size_t n) {
    if (b.len + n > b.cap) {
        size_t cap = b.cap ? b.cap * 2 : 1024;
        while (cap < b.len + n) cap *= 2;
        b.data = (uint8_t*)krealloc(b.data, cap);
        b.cap = cap;
    }
    memcpy(b.data + b.len, p, n);
    b.len += n;
}
void append_cb(void* ctx, const void* p, size_t n) { append(*(Bytes*)ctx, p, n); }

uint8_t* dup(const void* p, size_t n) { auto* d = (uint8_t*)kmalloc(n ? n : 1); memcpy(d, p, n); return d; }

void add_certificate(const uint8_t* der, size_t len) {
    Bytes dn{};
    br_x509_decoder_context dc;
    br_x509_decoder_init(&dc, append_cb, &dn);
    br_x509_decoder_push(&dc, der, len);
    const br_x509_pkey* pk = br_x509_decoder_get_pkey(&dc);
    if (!pk || br_x509_decoder_last_error(&dc)) { kfree(dn.data); return; }
    if (anchor_count == anchor_cap) {
        anchor_cap = anchor_cap ? anchor_cap * 2 : 64;
        anchors = (br_x509_trust_anchor*)krealloc(anchors, anchor_cap * sizeof(br_x509_trust_anchor));
    }
    br_x509_trust_anchor& ta = anchors[anchor_count];
    memset(&ta, 0, sizeof(ta));
    ta.dn.data = dn.data;
    ta.dn.len = dn.len;
    ta.flags = br_x509_decoder_isCA(&dc) ? BR_X509_TA_CA : 0;   // non-CA = pinned end-entity key
    ta.pkey.key_type = pk->key_type;
    if (pk->key_type == BR_KEYTYPE_RSA) {
        ta.pkey.key.rsa.n = dup(pk->key.rsa.n, pk->key.rsa.nlen); ta.pkey.key.rsa.nlen = pk->key.rsa.nlen;
        ta.pkey.key.rsa.e = dup(pk->key.rsa.e, pk->key.rsa.elen); ta.pkey.key.rsa.elen = pk->key.rsa.elen;
    } else if (pk->key_type == BR_KEYTYPE_EC) {
        ta.pkey.key.ec.curve = pk->key.ec.curve;
        ta.pkey.key.ec.q = dup(pk->key.ec.q, pk->key.ec.qlen); ta.pkey.key.ec.qlen = pk->key.ec.qlen;
    } else { kfree(dn.data); return; }
    anchor_count++;
}

void load_pem_file(const char* path) {
    uint8_t* data; uint64_t size;
    if (!vfs::read_all(path, &data, &size)) return;
    br_pem_decoder_context pc;
    br_pem_decoder_init(&pc);
    Bytes der{};
    bool cert = false;
    const uint8_t* p = data;
    size_t left = size;
    int extra_nl = 1;
    while (left > 0 || extra_nl) {
        if (!left) { static const uint8_t nl = '\n'; p = &nl; left = 1; extra_nl = 0; }
        size_t used = br_pem_decoder_push(&pc, p, left);
        p += used; left -= used;
        switch (br_pem_decoder_event(&pc)) {
        case BR_PEM_BEGIN_OBJ: {
            const char* name = br_pem_decoder_name(&pc);
            cert = !strcmp(name, "CERTIFICATE") || !strcmp(name, "X509 CERTIFICATE");
            der.len = 0;
            br_pem_decoder_setdest(&pc, cert ? append_cb : nullptr, &der);
            break;
        }
        case BR_PEM_END_OBJ:
            if (cert && der.len) add_certificate(der.data, der.len);
            cert = false;
            break;
        case BR_PEM_ERROR:
            left = 0; extra_nl = 0;
            break;
        default: break;
        }
    }
    kfree(der.data);
    kfree(data);
}

void ensure_loaded() {
    MutexGuard g(trust_lock);
    if (loaded) return;
    load_pem_file("/system/ssl/ca-bundle.pem");
    load_pem_file("/etc/ssl/extra-ca.pem");
    loaded = true;
}

// ---------------------------------------------------------------- I/O glue
int low_read(void* ctx, unsigned char* buf, size_t len) {
    auto* c = (tls::Conn*)ctx;
    long n = net::recv(c->stream, buf, len, c->timeout);
    return n > 0 ? (int)n : -1;
}

int low_write(void* ctx, const unsigned char* buf, size_t len) {
    auto* c = (tls::Conn*)ctx;
    long n = net::send(c->stream, buf, len, c->timeout);
    return n > 0 ? (int)n : -1;
}

const char* describe(int err) {
    switch (err) {
    case BR_ERR_X509_EXPIRED:         return "certifikat serveru vyprsel nebo jeste neplati (zkontroluj datum a cas)";
    case BR_ERR_X509_BAD_SERVER_NAME: return "certifikat nepatri tomuto serveru";
    case BR_ERR_X509_NOT_TRUSTED:     return "certifikat serveru nevydala duveryhodna autorita";
    case BR_ERR_X509_NOT_CA:          return "neplatny retezec certifikatu";
    case BR_ERR_BAD_VERSION:          return "server nepodporuje TLS 1.2";
    case BR_ERR_BAD_CIPHER_SUITE:
    case BR_ERR_NO_CLIENT_AUTH:       return "server nepodporuje bezpecne sifry";
    case BR_ERR_IO:                   return "spojeni bylo preruseno";
    default:                          return nullptr;
    }
}

} // namespace

namespace tls {

int trust_anchors() { ensure_loaded(); return (int)anchor_count; }

void reload_trust() {
    MutexGuard g(trust_lock);
    loaded = false;               // old anchors are kept: live connections may still reference them
    anchor_count = 0;
    anchors = nullptr;
    anchor_cap = 0;
}

Conn* connect(const char* host, uint16_t port, uint32_t timeout_ms, char* error, size_t error_size, net::Err* code) {
    if (code) *code = net::TLS;
    ensure_loaded();
    if (!anchor_count) { ksnprintf(error, error_size, "chybi korenove certifikaty (/system/ssl/ca-bundle.pem)"); return nullptr; }
    const char* why = nullptr;
    net::Stream* s = net::connect(host, port, timeout_ms, &why, code);
    if (!s) { ksnprintf(error, error_size, "%s", why ? why : "spojeni selhalo"); return nullptr; }

    auto* c = new Conn;
    c->stream = s;
    c->timeout = timeout_ms;
    br_ssl_client_init_full(&c->sc, &c->xc, anchors, anchor_count);
    uint64_t now = rtc::unix_time();
    br_x509_minimal_set_time(&c->xc, (uint32_t)(now / 86400 + 719528), (uint32_t)(now % 86400));
    br_ssl_engine_set_buffer(&c->sc.eng, c->buf, sizeof(c->buf), 1);
    uint8_t seed[48];
    crypto::random_bytes(seed, sizeof(seed));
    br_ssl_engine_inject_entropy(&c->sc.eng, seed, sizeof(seed));
    if (!br_ssl_client_reset(&c->sc, host, 0)) { close(c); ksnprintf(error, error_size, "TLS nelze inicializovat"); return nullptr; }
    br_sslio_init(&c->io, &c->sc.eng, low_read, c, low_write, c);

    // drive the handshake to completion now, so certificate errors are reported here
    bool io_failed = false;
    for (;;) {
        unsigned st = br_ssl_engine_current_state(&c->sc.eng);
        if (st & BR_SSL_CLOSED) break;
        if (st & (BR_SSL_SENDAPP | BR_SSL_RECVAPP)) return c;
        if (st & BR_SSL_SENDREC) {
            size_t len; unsigned char* rec = br_ssl_engine_sendrec_buf(&c->sc.eng, &len);
            int n = low_write(c, rec, len);
            if (n < 0) { io_failed = true; break; }
            br_ssl_engine_sendrec_ack(&c->sc.eng, (size_t)n);
            continue;
        }
        if (st & BR_SSL_RECVREC) {
            size_t len; unsigned char* rec = br_ssl_engine_recvrec_buf(&c->sc.eng, &len);
            int n = low_read(c, rec, len);
            if (n < 0) { io_failed = true; break; }
            br_ssl_engine_recvrec_ack(&c->sc.eng, (size_t)n);
            continue;
        }
        break;
    }
    int err = br_ssl_engine_last_error(&c->sc.eng);
    const char* text = describe(err ? err : (io_failed ? BR_ERR_IO : 0));
    if (text) ksnprintf(error, error_size, "TLS: %s", text);
    else ksnprintf(error, error_size, "TLS: chyba %d pri navazovani spojeni", err);
    close(c);
    return nullptr;
}

long write(Conn* c, const void* data, size_t len) {
    if (br_sslio_write_all(&c->io, data, len) < 0 || br_sslio_flush(&c->io) < 0) return -1;
    return (long)len;
}

long read(Conn* c, void* buf, size_t len) {
    int n = br_sslio_read(&c->io, buf, len);
    if (n > 0) return n;
    int err = br_ssl_engine_last_error(&c->sc.eng);
    return (err == BR_ERR_OK || err == BR_ERR_IO) ? 0 : -1;   // many servers just close TCP after the response
}

void close(Conn* c) {
    if (!c) return;
    net::close(c->stream);
    delete c;
}

}
