// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "update_channel.h"
#include "fs_policy.h"
#include "installer.h"
#include "license.h"
#include "system.h"
#include "updater.h"
#include "../drivers/serial.h"
#include "../fs/vfs.h"
#include "../lib/crypto.h"
#include "../lib/json.h"
#include "../lib/mutex.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../net/http.h"
#include "../net/stream.h"
#include "../sched/sched.h"

#ifndef ENOA_UPDATE_CHANNEL_URL
#define ENOA_UPDATE_CHANNEL_URL "https://enoasoft.cz/enoaos/channel.json"
#endif

namespace {

constexpr const char* CHANNEL_FILE = "/etc/update-channel";
constexpr const char* POLICY_FILE  = "/etc/update-policy";
constexpr const char* DIR          = "/system/update";
constexpr const char* INCOMING     = "/system/update/incoming.enu";
constexpr const char* PENDING      = "/system/update/pending.enu";
constexpr uint64_t MAX_PACKAGE     = 32ULL << 20;

char url_buf[256];
char available_version[16];
Mutex lock;

bool read_line_file(const char* path, char* out, size_t size) {
    uint8_t* d; uint64_t n;
    if (!vfs::read_all(path, &d, &n)) return false;
    size_t k = 0;
    for (uint64_t i = 0; i < n && d[i] != '\n' && d[i] != '\r' && k + 1 < size; i++) out[k++] = (char)d[i];
    out[k] = 0;
    kfree(d);
    return k > 0;
}

int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool valid_version(const char* v) {
    int dots = 0, digits = 0;
    for (; *v; v++) {
        if (*v == '.') { if (!digits) return false; dots++; digits = 0; }
        else if (*v >= '0' && *v <= '9') digits++;
        else return false;
    }
    return dots == 2 && digits;
}

// relative references must not contain a scheme or climb out of the channel directory
bool unsafe_reference(const char* s) {
    for (const char* p = s; *p; p++) if ((p[0] == '.' && p[1] == '.') || p[0] == ':') return true;
    return false;
}

// relative package_url ("releases/x.enu") is resolved against the channel URL directory
bool resolve_url(const char* base, const char* ref, char* out, size_t size) {
    if (!strncmp(ref, "https://", 8)) { ksnprintf(out, size, "%s", ref); return true; }
    if (!strncmp(ref, "http://", 7) || unsafe_reference(ref)) return false;
    size_t cut = strlen(base);
    while (cut && base[cut - 1] != '/') cut--;
    if (!cut || cut + strlen(ref) + 1 > size) return false;
    memcpy(out, base, cut);
    ksnprintf(out + cut, size - cut, "%s", ref);
    return true;
}

void log(const char* fmt, const char* a, const char* b = "") {
    char line[256]; ksnprintf(line, sizeof(line), fmt, a, b);
    serial::write(line);
}

void worker(void*) {
    sched::sleep_ms(120000);                               // let the desktop and activation settle
    for (;;) {
        uint64_t wait = 24ULL * 3600 * 1000;
        update_channel::Policy p = update_channel::policy();
        if (p != update_channel::OFF) {
            if (!net::online()) wait = 10ULL * 60 * 1000;
            else {
                update_channel::Release r;
                char msg[200];
                if (!update_channel::check(r, msg, sizeof(msg))) { log("[update] kontrola selhala: %s\r\n", msg); wait = 6ULL * 3600 * 1000; }
                else if (update_channel::is_newer(r)) {
                    log("[update] k dispozici EnoaOS %s\r\n", r.version);
                    char staged[16];
                    if (p == update_channel::AUTO && !(update_channel::staged_version(staged, sizeof(staged)) && !strcmp(staged, r.version))) {
                        bool ok = update_channel::stage(r, msg, sizeof(msg));
                        log(ok ? "[update] %s\r\n" : "[update] stazeni selhalo: %s\r\n", msg);
                    }
                }
            }
        }
        sched::sleep_ms(wait);
    }
}

}

namespace update_channel {

const char* url() {
    if (read_line_file(CHANNEL_FILE, url_buf, sizeof(url_buf))) return url_buf;
    return ENOA_UPDATE_CHANNEL_URL;
}

Policy policy() {
    char p[16];
    if (!read_line_file(POLICY_FILE, p, sizeof(p))) return NOTIFY;
    if (!strcmp(p, "off")) return OFF;
    if (!strcmp(p, "auto")) return AUTO;
    return NOTIFY;
}

const char* policy_name(Policy p) { return p == OFF ? "off" : p == AUTO ? "auto" : "notify"; }

int set_policy(Policy p) {
    fs_policy::Grant grant_(fs_policy::SETTINGS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    const char* n = policy_name(p);
    vfs::mkdir("/etc");
    return vfs::write_all(POLICY_FILE, n, strlen(n));
}

bool check(Release& r, char* message, size_t size) {
    memset(&r, 0, sizeof(r));
    if (!net::online()) { ksnprintf(message, size, "sit neni pripojena"); return false; }
    web::Address a{};
    const char* channel = url();
    if (!web::parse(channel, a) || !a.tls) { ksnprintf(message, size, "kanal musi byt https:// adresa (%s)", channel); return false; }
    static char raw[8192];
    size_t got = 0; char err[160];
    MutexGuard g(lock);
    if (!http::exchange("GET", a, nullptr, nullptr, 0, raw, sizeof(raw), &got, err, sizeof(err))) {
        ksnprintf(message, size, "kanal nedostupny: %s", err); return false;
    }
    int status; char* body; size_t blen;
    if (!http::parse(raw, got, &status, &body, &blen) || status != 200) { ksnprintf(message, size, "kanal vratil neplatnou odpoved"); return false; }
    uint64_t schema = 0; char pkg[256], sha[72];
    if (!json::get_u64(body, "schema", &schema) || schema != 1) { ksnprintf(message, size, "neznamy format kanalu"); return false; }
    if (!json::get_string(body, "version", r.version, sizeof(r.version)) || !valid_version(r.version) ||
        !json::get_string(body, "package_url", pkg, sizeof(pkg)) || !json::get_u64(body, "size", &r.size) ||
        !json::get_string(body, "sha256", sha, sizeof(sha)) || strlen(sha) != 64) {
        ksnprintf(message, size, "kanal ma neuplne udaje"); return false;
    }
    for (int i = 0; i < 32; i++) {
        int hi = hexval(sha[2 * i]), lo = hexval(sha[2 * i + 1]);
        if (hi < 0 || lo < 0) { ksnprintf(message, size, "neplatny SHA-256 v kanalu"); return false; }
        r.sha256[i] = (uint8_t)(hi << 4 | lo);
    }
    if (!r.size || r.size > MAX_PACKAGE) { ksnprintf(message, size, "neplatna velikost balicku"); return false; }
    if (!resolve_url(channel, pkg, r.url, sizeof(r.url))) { ksnprintf(message, size, "balicek musi byt na https:// adrese"); return false; }
    bool dev = false;
    json::get_bool(body, "development_key", &dev);
    r.development_key = dev;
    if (dev != updater::dev_key()) {
        ksnprintf(message, size, dev ? "kanal nabizi vyvojova sestaveni, tento system je produkcni"
                                     : "kanal nabizi produkcni sestaveni, tento system pouziva vyvojovy klic");
        return false;
    }
    if (is_newer(r)) {
        memcpy(available_version, r.version, sizeof(available_version));
        ksnprintf(message, size, "k dispozici EnoaOS %s (%lu KiB)", r.version, r.size >> 10);
    } else {
        available_version[0] = 0;
        ksnprintf(message, size, "system je aktualni (kanal nabizi %s)", r.version);
    }
    return true;
}

bool is_newer(const Release& r) {
    char installed[16] = "0.0.0";
    sys_info::installed_version("/", installed, sizeof(installed));
    return sys_info::compare_versions(r.version, installed) > 0;
}

bool stage(const Release& r, char* message, size_t size, void (*progress)(uint64_t, uint64_t)) {
    fs_policy::Grant grant_(fs_policy::UPDATE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    if (sys_info::live()) { ksnprintf(message, size, "v live rezimu se aktualizuje pres install"); return false; }
    if (!is_newer(r)) { ksnprintf(message, size, "verze %s neni novejsi nez nainstalovana", r.version); return false; }
    installer::mkdir_p(DIR);
    http::Download d;
    char err[160];
    {
        MutexGuard g(lock);
        if (!http::download(r.url, INCOMING, r.size, &d, err, sizeof(err), progress)) {
            ksnprintf(message, size, "stazeni selhalo: %s", err); return false;
        }
    }
    auto reject = [&](const char* why) { vfs::unlink(INCOMING); ksnprintf(message, size, "balicek odmitnut: %s", why); return false; };
    if (d.bytes != r.size) return reject("velikost nesouhlasi s kanalem");
    if (!crypto::ct_equal(d.sha256, r.sha256, 32)) return reject("SHA-256 nesouhlasi s kanalem");
    updater::Manifest m; const char* why = nullptr;
    if (updater::verify(INCOMING, &m, &why)) return reject(why ? why : "neplatny podpis");
    if (strcmp(m.version, r.version)) return reject("verze v balicku nesouhlasi s kanalem");

    uint8_t* data; uint64_t n;                            // FAT32 has no rename: copy, then drop the temp file
    if (!vfs::read_all(INCOMING, &data, &n)) return reject("cteni staheho souboru selhalo");
    int e = vfs::write_all(PENDING, data, n);
    kfree(data);
    vfs::unlink(INCOMING);
    if (e) { ksnprintf(message, size, "balicek nelze pripravit: %s", vfs::strerror(e)); return false; }
    ksnprintf(message, size, "EnoaOS %s stazen a overen (%lu KiB), nainstaluje se pri pristim startu", r.version, n >> 10);
    return true;
}

bool staged_version(char* out, size_t size) {
    updater::Manifest m; const char* why = nullptr;
    vfs::Inode node;
    if (!vfs::lookup(PENDING, node) || updater::verify(PENDING, &m, &why)) return false;
    ksnprintf(out, size, "%s", m.version);
    return true;
}

const char* available() { return available_version[0] ? available_version : nullptr; }

void start_background() { sched::spawn_kernel("updated", worker, nullptr); }

}
