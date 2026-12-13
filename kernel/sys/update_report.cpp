// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "update_report.h"
#include "fs_policy.h"
#include "slots.h"
#include "update_channel.h"
#include "../../common/bootstate.h"
#include "../drivers/serial.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../net/http.h"
#include "../net/stream.h"

#ifndef ENOA_UPDATE_REPORT_URL
#define ENOA_UPDATE_REPORT_URL "https://api.enoaos.com/api/v1/modules/updates/reports"
#endif

namespace bs = enoa::bootstate;

namespace {

constexpr const char* SWITCH  = "/etc/update-report";
constexpr const char* QUEUE   = "/system/update/report.json";
constexpr const char* SEEN    = "/system/update/report-seen";      // last rollback already queued

bool read_text(const char* path, char* out, unsigned size) {
    uint8_t* d; uint64_t n;
    if (!vfs::read_all(path, &d, &n)) return false;
    unsigned k = 0;
    for (uint64_t i = 0; i < n && k + 1 < size && d[i] != '\n' && d[i] != '\r'; i++) out[k++] = (char)d[i];
    out[k] = 0;
    kfree(d);
    return k > 0;
}

bool plain(const char* v) {                         // versions only: digits and dots
    if (!*v) return false;
    for (; *v; v++) if (!(*v == '.' || (*v >= '0' && *v <= '9'))) return false;
    return true;
}

void queue(const char* result, const char* version, const char* previous) {
    if (!update_report::enabled()) return;
    if (!plain(version)) { serial::write("[update] hlaseni vysledku: neznama verze\r\n"); return; }
    char body[200];
    ksnprintf(body, sizeof(body), "{\"schema\":1,\"version\":\"%s\",\"previous_version\":\"%s\",\"channel\":\"%s\",\"result\":\"%s\"}",
              version, plain(previous) ? previous : "", update_channel::custom() ? "custom" : update_channel::track(), result);
    fs_policy::Grant grant_(fs_policy::UPDATE | fs_policy::SYSTEM);
    vfs::mkdir("/system/update");
    int e = vfs::write_all(QUEUE, body, strlen(body));
    char line[128];
    ksnprintf(line, sizeof(line), e ? "[update] hlaseni vysledku nelze ulozit: %s\r\n" : "[update] hlaseni vysledku pripraveno (%s)\r\n",
              e ? vfs::strerror(e) : result);
    serial::write(line);
}

}

namespace update_report {

bool enabled() { char v[8]; return read_text(SWITCH, v, sizeof(v)) && !strcmp(v, "on"); }

int set_enabled(bool on) {
    fs_policy::Grant grant_(fs_policy::SETTINGS | fs_policy::SYSTEM | fs_policy::UPDATE);
    vfs::mkdir("/etc");
    if (!on) vfs::unlink(QUEUE);                     // nothing queued leaves after opting out
    return vfs::write_all(SWITCH, on ? "on" : "off", on ? 2 : 3);
}

void installed(const char* version, const char* previous) { queue("installed", version, previous); }

// The loader started the confirmed system because the pending one used up its
// tries: report that version as rolled back, once.
void after_boot() {
    bs::State s; int which;
    if (!slots::read_state(s, which) || s.pending == bs::NONE || s.tries || s.pending == s.active) return;
    if (s.pending != bs::SLOT_A && s.pending != bs::SLOT_B) return;
    char tried[16], seen[32], key[32];
    { memcpy(tried, s.version[s.pending - 1], 15); tried[15] = 0; }
    ksnprintf(key, sizeof(key), "%s/%u", tried, s.seq);
    if (read_text(SEEN, seen, sizeof(seen)) && !strcmp(seen, key)) return;
    char previous[16] = "";
    if (s.active == bs::SLOT_A || s.active == bs::SLOT_B) { memcpy(previous, s.version[s.active - 1], 15); previous[15] = 0; }
    queue("rolled_back", tried, previous);
    fs_policy::Grant grant_(fs_policy::UPDATE | fs_policy::SYSTEM);
    vfs::mkdir("/system/update");
    vfs::write_all(SEEN, key, strlen(key));
}

bool pending(char* body, unsigned size) { return read_text(QUEUE, body, size); }

void send_pending() {
    char body[256];
    if (!pending(body, sizeof(body))) return;
    if (!enabled()) { fs_policy::Grant g(fs_policy::UPDATE | fs_policy::SYSTEM); vfs::unlink(QUEUE); return; }
    if (!net::online()) return;
    web::Address a{};
    if (!web::parse(ENOA_UPDATE_REPORT_URL, a) || !a.tls) return;
    char raw[512], err[160]; size_t got = 0;
    if (!http::exchange("POST", a, "application/json", body, strlen(body), raw, sizeof(raw), &got, err, sizeof(err))) return;
    int status = 0; char* reply; size_t rlen;
    http::parse(raw, got, &status, &reply, &rlen);
    char line[96]; ksnprintf(line, sizeof(line), "[update] hlaseni vysledku odeslano (HTTP %d)\r\n", status);
    serial::write(line);
    fs_policy::Grant grant_(fs_policy::UPDATE | fs_policy::SYSTEM);
    vfs::unlink(QUEUE);                              // one attempt per result; no retry loop on the server's answer
}

}
