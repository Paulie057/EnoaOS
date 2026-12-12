// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "activation.h"
#include "../../common/activation_claim.h"
#include "fs_policy.h"
#include "users.h"
#include "../drivers/rtc.h"
#include "../drivers/serial.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../lib/ed25519.h"
#include "../lib/json.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../net/http.h"
#include "../net/network.h"
#include "../net/stream.h"
#include "../sched/sched.h"
#include "../version.h"

#ifndef ENOA_ACTIVATION_URL
#define ENOA_ACTIVATION_URL "https://license.enoasoft.cz/v1/activate"
#endif

namespace {

constexpr const char* TOKEN_FILE   = "/etc/activation";
constexpr const char* INSTALL_FILE = "/etc/license.time";
constexpr const char* MACHINE_FILE = "/etc/machine-id";
constexpr const char* SERVER_FILE  = "/etc/activation-server";
constexpr const char* DOMAIN       = "ENOA-ACTIVATION-v1";
constexpr int PAYLOAD = 48, SIG = 64, BLOB = PAYLOAD + SIG;
constexpr uint64_t RENEW_BEFORE = 30ULL * 86400;

Mutex online_lock;
char url_buf[192];

using Token=activation_claim::Token;

uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int b32_decode(const char* t, uint8_t* out, int max) {
    uint32_t acc = 0; int bits = 0, n = 0;
    for (; *t; t++) {
        char c = *t; int v;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= '2' && c <= '7') v = c - '2' + 26;
        else if (c == '-' || c == '=' || c == ' ' || c == '\n' || c == '\r') continue;
        else return -1;
        acc = (acc << 5) | v; bits += 5;
        if (bits >= 8) { bits -= 8; if (n >= max) return -1; out[n++] = (uint8_t)(acc >> bits); }
    }
    return n;
}

bool read_text(const char* path, char* out, size_t size) {
    uint8_t* d; uint64_t n;
    if (!vfs::read_all(path, &d, &n)) return false;
    size_t k = 0;
    for (uint64_t i = 0; i < n && k < size - 1; i++) if (d[i] != '\n' && d[i] != '\r') out[k++] = (char)d[i];
    out[k] = 0;
    kfree(d);
    return k > 0;
}

bool parse_token(const char* text, Token& t) {
    uint8_t blob[BLOB + 4];
    if (b32_decode(text, blob, sizeof(blob)) != BLOB || memcmp(blob, "ENA1", 4)) return false;
    uint8_t msg[18 + PAYLOAD];
    memcpy(msg, DOMAIN, 18);
    memcpy(msg + 18, blob, PAYLOAD);
    if (!crypto::ed25519_verify(blob + PAYLOAD, msg, sizeof(msg), license::signing_key())) return false;
    t.license_id = rd32(blob + 4) | (uint64_t)rd32(blob + 8) << 32;
    memcpy(t.machine, blob + 12, 16);
    t.seats = (uint16_t)(blob[28] | blob[29] << 8);
    t.seats_used = (uint16_t)(blob[30] | blob[31] << 8);
    t.issued = rd32(blob + 32);
    t.valid_until = rd32(blob + 36);
    t.edition = blob[40];
    for(unsigned i=41;i<48;i++)if(blob[i])return false;
    return true;
}

void fingerprint(uint8_t out[16]) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    char id[40];
    if (!read_text(MACHINE_FILE, id, sizeof(id))) {
        uint8_t r[16]; crypto::random_bytes(r, sizeof(r));
        crypto::to_hex(r, sizeof(r), id);
        vfs::mkdir("/etc");
        vfs::write_all(MACHINE_FILE, id, 32);
    }
    uint8_t mac[6]; network::mac(mac);
    crypto::Sha256 h;
    h.update("ENOA-MACHINE-v1", 15);
    h.update(id, strlen(id));
    h.update(mac, 6);
    uint8_t d[32]; h.final(d);
    memcpy(out, d, 16);
}

uint64_t install_time() {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    char t[24];
    if (read_text(INSTALL_FILE, t, sizeof(t))) {
        uint64_t v = 0;
        for (const char* p = t; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0');
        if (v) return v;
    }
    uint64_t now = rtc::unix_time();
    char buf[24]; int n = ksnprintf(buf, sizeof(buf), "%lu\n", now);
    vfs::write_all(INSTALL_FILE, buf, n);
    return now;
}

bool post(const char* endpoint_suffix, char* license_text, char* message, size_t size, char* token_out, size_t token_size) {
    web::Address addr{};
    char url[224];
    const char* base = activation::server_url();
    if (endpoint_suffix) {                                        // .../activate -> .../deactivate
        ksnprintf(url, sizeof(url), "%s", base);
        char* slash = url; for (char* c = url; *c; c++) if (*c == '/') slash = c;
        ksnprintf(slash + 1, sizeof(url) - (slash + 1 - url), "%s", endpoint_suffix);
    } else ksnprintf(url, sizeof(url), "%s", base);
    if (!web::parse(url, addr)) { ksnprintf(message, size, "neplatna adresa aktivacniho serveru: %s", url); return false; }

    char machine[33]; activation::machine_id(machine);
    char body[512];
    int n = ksnprintf(body, sizeof(body), "{\"license\":\"%s\",\"machine\":\"%s\",\"hostname\":\"%s\",\"version\":\"%s\"}",
                      license_text, machine, users::hostname(), ENOA_VERSION);
    if (n >= (int)sizeof(body)) { ksnprintf(message, size, "licencni klic je prilis dlouhy"); return false; }

    static char response[4096];
    size_t got = 0; char err[160];
    if (!http::exchange("POST", addr, "application/json", body, (size_t)n, response, sizeof(response), &got, err, sizeof(err))) {
        ksnprintf(message, size, "server nedostupny (%s)", err);
        return false;
    }
    int status; char* reply; size_t reply_len;
    if (!http::parse(response, got, &status, &reply, &reply_len)) { ksnprintf(message, size, "neplatna odpoved serveru"); return false; }
    if (status != 200) {
        char m[200];
        if (json::get_string(reply, "message", m, sizeof(m))) ksnprintf(message, size, "%s", m);
        else ksnprintf(message, size, "server odmitl pozadavek (HTTP %d)", status);
        return false;
    }
    if (token_out && !json::get_string(reply, "token", token_out, token_size)) { ksnprintf(message, size, "odpoved neobsahuje token"); return false; }
    return true;
}

bool load_license(char* out, size_t size) { return read_text("/etc/license", out, size); }

void log(const char* fmt, const char* a) {
    char line[200]; ksnprintf(line, sizeof(line), fmt, a);
    serial::write(line);
}

void worker(void*) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    sched::sleep_ms(5000);
    for (;;) {
        uint64_t wait_ms = 60ULL * 60 * 1000;                     // retry hourly on failure
        const license::Info& li = license::current();
        bool paid = li.installed && li.valid;
        bool renew = paid && (!li.activated || li.activated_until < rtc::unix_time() + RENEW_BEFORE);
        if (!paid) wait_ms = 10ULL * 60 * 1000;
        else if (!renew) wait_ms = 24ULL * 60 * 60 * 1000;
        else if (net::online()) {
            char msg[200];
            bool ok = activation::activate_online(msg, sizeof(msg));
            log(ok ? "[activation] %s\r\n" : "[activation] selhalo: %s\r\n", msg);
            if (ok) wait_ms = 24ULL * 60 * 60 * 1000;
        } else wait_ms = 30ULL * 1000;                              // wait for the network
        sched::sleep_ms(wait_ms);
    }
}

} // namespace

namespace activation {

const char* server_url() {
    if (read_text(SERVER_FILE, url_buf, sizeof(url_buf))) return url_buf;
    return ENOA_ACTIVATION_URL;
}

void machine_id(char out[33]) {
    uint8_t fp[16]; fingerprint(fp);
    crypto::to_hex(fp, 16, out);
}

void evaluate(license::Info& li) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    li.activated = false; li.activated_until = 0; li.seats_used = 0; li.grace_days = 0;
    if (!li.valid || li.edition == license::FREE) return;
    char text[256];
    Token t;
    uint64_t now = rtc::unix_time();
    if (read_text(TOKEN_FILE, text, sizeof(text)) && parse_token(text, t)) {
        uint8_t fp[16]; fingerprint(fp);
        if (activation_claim::matches(t,li.id,li.edition,li.seats,fp,now)) {
            li.activated = true;
            li.activated_until = t.valid_until;
            li.seats_used = t.seats_used;
            return;
        }
    }
    uint64_t since = install_time();
    int64_t left = GRACE_DAYS - (int64_t)((now > since ? now - since : 0) / 86400);
    li.grace_days = left > 0 ? (int)left : 0;
    if (left <= 0) {
        li.edition = license::FREE;
        li.problem = "licence nebyla aktivovana online - pripoj pocitac k internetu (license online)";
    }
}

void license_installed() {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    vfs::unlink(TOKEN_FILE);
    char buf[24]; int n = ksnprintf(buf, sizeof(buf), "%lu\n", rtc::unix_time());
    vfs::mkdir("/etc");
    vfs::write_all(INSTALL_FILE, buf, n);
}

void license_removed() {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    char msg[160];
    if (net::online()) deactivate_online(msg, sizeof(msg));
    vfs::unlink(TOKEN_FILE);
    vfs::unlink(INSTALL_FILE);
}

bool activate_online(char* message, size_t size) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    MutexGuard g(online_lock);
    char key[256];
    if (!load_license(key, sizeof(key))) { ksnprintf(message, size, "neni nainstalovana zadna licence"); return false; }
    if (!net::online()) { ksnprintf(message, size, "sit neni pripojena"); return false; }
    char token[256];
    if (!post(nullptr, key, message, size, token, sizeof(token))) return false;
    Token t;
    uint8_t fp[16]; fingerprint(fp);
    license::Info expected;
    if (!license::parse(key,expected) || !parse_token(token,t) ||
        !activation_claim::matches(t,expected.id,expected.edition,expected.seats,fp,rtc::unix_time())) {
        ksnprintf(message,size,"server vratil neplatny token");return false;
    }
    // A changed local entitlement must not accept a reply to the old one.
    if (!license::current().valid || license::current().id!=expected.id ||
        license::current().seats!=expected.seats) {
        ksnprintf(message,size,"licence se mezitim zmenila");return false;
    }
    int e = vfs::write_all(TOKEN_FILE, token, strlen(token));
    if (e) { ksnprintf(message, size, "token nelze ulozit: %s", vfs::strerror(e)); return false; }
    license::refresh();
    if(!license::current().activated){ksnprintf(message,size,"aktivaci nelze potvrdit");return false;}
    ksnprintf(message, size, "aktivovano online (%u z %u mist)", t.seats_used, t.seats);
    return true;
}

bool deactivate_online(char* message, size_t size) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    MutexGuard g(online_lock);
    char key[256];
    if (!load_license(key, sizeof(key))) { ksnprintf(message, size, "neni nainstalovana zadna licence"); return false; }
    if (!post("deactivate", key, message, size, nullptr, 0)) return false;
    ksnprintf(message, size, "misto na serveru uvolneno");
    return true;
}

void start_background() { sched::spawn_kernel("activationd", worker, nullptr); }

}
