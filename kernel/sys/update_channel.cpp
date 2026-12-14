// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "update_channel.h"
#include "fs_policy.h"
#include "installer.h"
#include "license.h"
#include "system.h"
#include "updater.h"
#include "update_report.h"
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

#ifndef ENOA_UPDATE_API_URL
#define ENOA_UPDATE_API_URL "https://api.enoaos.com/api/v1"
#endif

namespace {

constexpr const char* CHANNEL_FILE = "/etc/update-channel";
constexpr const char* POLICY_FILE  = "/etc/update-policy";
constexpr const char* TRACK_FILE   = "/etc/update-track";
constexpr const char* API_FILE     = "/etc/update-api";             // API base for test servers
constexpr size_t      RESPONSE_MAX = 64 * 1024;
constexpr const char* DIR          = "/system/update";
constexpr const char* INCOMING     = "/system/update/incoming.enu";
constexpr const char* PENDING      = "/system/update/pending.enu";
constexpr uint64_t MAX_PACKAGE     = 32ULL << 20;

char url_buf[256];
char track_buf[16];
char api_buf[192];
char waiting_version[16];          // newer release without a reviewed upgrade path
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

bool known_track(const char* t) { return !strcmp(t, "stable") || !strcmp(t, "beta") || !strcmp(t, "dev"); }

bool parse_sha(const char* sha, uint8_t out[32]) {
    if (strlen(sha) != 64) return false;
    for (int i = 0; i < 32; i++) {
        int hi = hexval(sha[2 * i]), lo = hexval(sha[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

// old format: one release in a flat channel.json
bool parse_channel(const char* body, const char* channel, update_channel::Release& r, char* message, size_t size) {
    char pkg[256], sha[72];
    if (!json::get_string(body, "version", r.version, sizeof(r.version)) || !valid_version(r.version) ||
        !json::get_string(body, "package_url", pkg, sizeof(pkg)) || !json::get_u64(body, "size", &r.size) ||
        !json::get_string(body, "sha256", sha, sizeof(sha))) {
        ksnprintf(message, size, "kanal ma neuplne udaje"); return false;
    }
    if (!parse_sha(sha, r.sha256)) { ksnprintf(message, size, "neplatny SHA-256 v kanalu"); return false; }
    if (!resolve_url(channel, pkg, r.url, sizeof(r.url))) { ksnprintf(message, size, "balicek musi byt na https:// adrese"); return false; }
    bool dev = false;
    json::get_bool(body, "development_key", &dev);
    r.development_key = dev;
    r.automatic_allowed = true;
    json::get_string(body, "notes", r.notes, sizeof(r.notes));
    return true;
}

// release catalog (docs/UPDATE_API.md): newest published .enu of the track for
// x86_64 whose signing key type matches this system
bool parse_catalog(const char* body, const char* track, update_channel::Release& r, char* message, size_t size,
                   const char* exact = nullptr) {
    bool automatic = false;
    if (!json::get_bool(body, "automatic_install", &automatic)) { ksnprintf(message, size, "katalog nema automatic_install"); return false; }
    static char item[2048];
    bool found = false, other_key = false, no_url = false;
    char installed[16] = "0.0.0", too_old[16] = "";
    sys_info::installed_version("/", installed, sizeof(installed));
    for (size_t i = 0; i < 100 && json::array_object(body, "artifacts", i, item, sizeof(item)); i++) {
        char v[16], ch[16], kind[8], arch[16], state[16], sha[72], url[256], minv[16];
        uint64_t sz = 0; bool dev = false;
        if (!json::get_string(item, "version", v, sizeof(v)) || !valid_version(v) || (exact && strcmp(v, exact)) ||
            !json::get_string(item, "channel", ch, sizeof(ch)) || strcmp(ch, track) ||
            !json::get_string(item, "kind", kind, sizeof(kind)) || strcmp(kind, "enu") ||
            !json::get_string(item, "architecture", arch, sizeof(arch)) || strcmp(arch, "x86_64") ||
            !json::get_string(item, "state", state, sizeof(state)) || strcmp(state, "published") ||
            !json::get_u64(item, "size_bytes", &sz) || !json::get_string(item, "sha256", sha, sizeof(sha)))
            continue;
        if (!json::get_string(item, "url", url, sizeof(url)) || strncmp(url, "https://", 8)) { no_url = true; continue; }
        // development_key is optional in the catalog: without it the signature check decides after the download
        if (!json::get_bool(item, "development_key", &dev)) dev = updater::dev_key();
        else if (dev != updater::dev_key()) { other_key = true; continue; }
        if (found && sys_info::compare_versions(v, r.version) <= 0) continue;
        if (json::get_string(item, "min_version", minv, sizeof(minv)) && valid_version(minv) &&
            sys_info::compare_versions(installed, minv) < 0) { ksnprintf(too_old, sizeof(too_old), "%s", v); continue; }
        update_channel::Release c{};
        if (!parse_sha(sha, c.sha256)) continue;
        ksnprintf(c.version, sizeof(c.version), "%s", v);
        ksnprintf(c.url, sizeof(c.url), "%s", url);
        c.size = sz;
        c.development_key = dev;
        c.automatic_allowed = automatic;
        json::get_string(item, "notes", c.notes, sizeof(c.notes));
        r = c;
        found = true;
    }
    if (found) return true;
    if (too_old[0]) ksnprintf(message, size, "EnoaOS %s vyzaduje novejsi system; preinstaluj z ISO (install -> aktualizovat)", too_old);
    else if (other_key) ksnprintf(message, size, updater::dev_key() ? "kanal %s nabizi jen produkcni sestaveni, tento system pouziva vyvojovy klic"
                                                                     : "kanal %s nabizi jen vyvojova sestaveni", track);
    else if (no_url) ksnprintf(message, size, "vydani v kanalu %s zatim nema adresu ke stazeni", track);
    else ksnprintf(message, size, "kanal %s zatim nenabizi zadne vydani", track);
    return false;
}

void log(const char* fmt, const char* a, const char* b = "") {
    char line[256]; ksnprintf(line, sizeof(line), fmt, a, b);
    serial::write(line);
}

void worker(void*) {
    sched::sleep_ms(120000);                               // let the desktop and activation settle
    for (;;) {
        uint64_t wait = 24ULL * 3600 * 1000;
        update_report::send_pending();                     // opt-in, queued only when enabled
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
                    if (p == update_channel::AUTO && r.automatic_allowed && !(update_channel::staged_version(staged, sizeof(staged)) && !strcmp(staged, r.version))) {
                        bool ok = update_channel::stage(r, msg, sizeof(msg));
                        log(ok ? "[update] %s\r\n" : "[update] stazeni selhalo: %s\r\n", msg);
                    } else if (p == update_channel::AUTO && !r.automatic_allowed)
                        log("[update] katalog nepovoluje automaticke stazeni; stahni prikazem update online\r\n", "");
                }
            }
        }
        sched::sleep_ms(wait);
    }
}

}

namespace update_channel {

const char* track() {
    if (read_line_file(TRACK_FILE, track_buf, sizeof(track_buf)) && known_track(track_buf)) return track_buf;
    return updater::dev_key() ? "dev" : "stable";
}

bool custom() { char probe[8]; return read_line_file(CHANNEL_FILE, probe, sizeof(probe)); }

const char* api() {
    if (read_line_file(API_FILE, api_buf, sizeof(api_buf))) return api_buf;
    return ENOA_UPDATE_API_URL;
}

const char* url() {
    if (read_line_file(CHANNEL_FILE, url_buf, sizeof(url_buf))) return url_buf;
    ksnprintf(url_buf, sizeof(url_buf), "%s/modules/updates/catalog?channel=%s&kind=enu&architecture=x86_64", api(), track());
    return url_buf;
}

const char* waiting() { return waiting_version[0] ? waiting_version : nullptr; }

int set_track(const char* name) {
    if (!known_track(name)) return vfs::E_INVAL;
    fs_policy::Grant grant_(fs_policy::SETTINGS | fs_policy::SYSTEM);   // maintenance scope for this operation only
    vfs::mkdir("/etc");
    available_version[0] = 0;
    return vfs::write_all(TRACK_FILE, name, strlen(name));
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

namespace {
// GET an https:// URL into the shared response buffer; body points into it
bool fetch(const char* address, char** body, int* status, char* message, size_t size) {
    web::Address a{};
    if (!web::parse(address, a) || !a.tls) { ksnprintf(message, size, "kanal musi byt https:// adresa (%s)", address); return false; }
    static char* raw = nullptr;
    if (!raw && !(raw = (char*)kmalloc(RESPONSE_MAX))) { ksnprintf(message, size, "nedostatek pameti"); return false; }
    size_t got = 0, blen; char err[160];
    if (!http::exchange("GET", a, nullptr, nullptr, 0, raw, RESPONSE_MAX, &got, err, sizeof(err))) {
        ksnprintf(message, size, "server aktualizaci nedostupny: %s", err); return false;
    }
    if (!http::parse(raw, got, status, body, &blen)) { ksnprintf(message, size, "server vratil neplatnou odpoved"); return false; }
    return true;
}
}

bool check(Release& r, char* message, size_t size) {
    memset(&r, 0, sizeof(r));
    if (!net::online()) { ksnprintf(message, size, "sit neni pripojena"); return false; }
    MutexGuard g(lock);
    char* body; int status = 0;
    char installed[16] = "0.0.0";
    sys_info::installed_version("/", installed, sizeof(installed));
    const char* reviewed = nullptr;
    char reviewed_buf[16];
    if (!custom()) {
        // API contract 1.9: install only the exact reviewed upgrade path the server confirms;
        // catalog presence alone is not permission (the signature is still checked here).
        char address[288];
        ksnprintf(address, sizeof(address), "%s/modules/updates/check?version=%s&channel=%s&architecture=x86_64", api(), installed, track());
        if (!fetch(address, &body, &status, message, size)) return false;
        if (status != 200) { ksnprintf(message, size, "kontrola aktualizaci selhala (HTTP %d)", status); return false; }
        uint64_t schema = 0; bool eligible = false;
        char state[40] = "", newer[16] = "";
        if (!json::get_u64(body, "schema", &schema) || schema != 1 || !json::get_string(body, "status", state, sizeof(state))) {
            ksnprintf(message, size, "neznamy format odpovedi serveru"); return false;
        }
        json::get_bool(body, "eligible_for_install", &eligible);
        if (!json::get_string(body, "latest_newer_enu_version", newer, sizeof(newer)) || !valid_version(newer)) newer[0] = 0;
        if (!json::get_string(body, "reviewed_enu_version", reviewed_buf, sizeof(reviewed_buf)) || !valid_version(reviewed_buf)) reviewed_buf[0] = 0;
        if (!reviewed_buf[0] || !eligible) {
            available_version[0] = 0;
            memcpy(waiting_version, newer, sizeof(waiting_version));
            if (newer[0]) ksnprintf(message, size, "EnoaOS %s je vydan, ale zatim neni schvalena cesta aktualizace z %s (%s)", newer, installed, state);
            else ksnprintf(message, size, "system je aktualni (kanal %s nema novejsi vydani)", track());
            return true;                             // nothing to install, not an error
        }
        reviewed = reviewed_buf;
        waiting_version[0] = 0;
    }
    char address[256];
    ksnprintf(address, sizeof(address), "%s", url());
    if (!fetch(address, &body, &status, message, size)) return false;
    if (status != 200) { ksnprintf(message, size, "kanal vratil neplatnou odpoved (HTTP %d)", status); return false; }
    uint64_t schema = 0;
    if (!json::get_u64(body, "schema", &schema) || schema != 1) { ksnprintf(message, size, "neznamy format kanalu"); return false; }
    bool catalog = json::has(body, "artifacts");
    if (catalog ? !parse_catalog(body, track(), r, message, size, reviewed)
                : !parse_channel(body, address, r, message, size)) {
        if (reviewed) ksnprintf(message, size, "schvalena verze %s v katalogu chybi", reviewed);
        return false;
    }
    if (!r.size || r.size > MAX_PACKAGE) { ksnprintf(message, size, "neplatna velikost balicku"); return false; }
    if (r.development_key != updater::dev_key()) {
        ksnprintf(message, size, r.development_key ? "kanal nabizi vyvojova sestaveni, tento system je produkcni"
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

bool recovery(char* message, size_t size) {
    message[0] = 0;
    if (custom() || !net::online()) return false;
    char installed[16] = "0.0.0", address[288];
    sys_info::installed_version("/", installed, sizeof(installed));
    ksnprintf(address, sizeof(address), "%s/modules/updates/recovery?version=%s&channel=%s&architecture=x86_64", api(), installed, track());
    MutexGuard g(lock);
    char* body; int status = 0; char err[120];
    if (!fetch(address, &body, &status, err, sizeof(err)) || status != 200) return false;
    static char object[512], part[256];
    bool review = false;
    json::get_bool(body, "review_recommended", &review);
    char enu[16] = "", iso[16] = "";
    if (json::get_object(body, "artifacts", object, sizeof(object))) {
        if (json::get_object(object, "enu", part, sizeof(part))) json::get_string(part, "state", enu, sizeof(enu));
        if (json::get_object(object, "iso", part, sizeof(part))) json::get_string(part, "state", iso, sizeof(iso));
    }
    if (!strcmp(enu, "withdrawn") || !strcmp(iso, "withdrawn"))
        ksnprintf(message, size, "EnoaOS %s byl stazen z distribuce; zvaz aktualizaci nebo navrat (update rollback)", installed);
    else if (review) ksnprintf(message, size, "EnoaSoft doporucuje zkontrolovat tuto verzi (%s)", installed);
    return message[0] != 0;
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
