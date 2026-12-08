// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "license.h"
#include "fs_policy.h"
#include "../drivers/rtc.h"
#include "../fs/vfs.h"
#include "../lib/ed25519.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "activation.h"

namespace {

const uint8_t PUBLIC_KEY[32] = {
#include "license_pubkey.inc"
};

constexpr const char* LICENSE_FILE = "/etc/license";
constexpr int PAYLOAD = 56, SIG = 64, BLOB = PAYLOAD + SIG;

license::Info info{license::FREE, false, false, {}, 1, 0, 0, 0, nullptr, false, 0, 0, 0};

uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// base32 (RFC 4648), ignores '-', whitespace and an optional "ENOA" prefix
int base32_decode(const char* text, uint8_t* out, int max) {
    const char* p = text;
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    if ((p[0] | 0x20) == 'e' && (p[1] | 0x20) == 'n' && (p[2] | 0x20) == 'o' && (p[3] | 0x20) == 'a') p += 4;
    uint32_t acc = 0; int bits = 0, n = 0;
    for (; *p; p++) {
        char c = *p;
        int v;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= '2' && c <= '7') v = c - '2' + 26;
        else if (c == '-' || c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '=') continue;
        else return -1;
        acc = (acc << 5) | v; bits += 5;
        if (bits >= 8) {
            bits -= 8;
            if (n >= max) return -1;
            out[n++] = (uint8_t)(acc >> bits);
        }
    }
    return n;
}

} // namespace

namespace license {

bool dev_key() {
#ifdef ENOA_DEV_LICENSE_KEY
    return true;
#else
    return false;
#endif
}

const uint8_t* signing_key() { return PUBLIC_KEY; }

const char* edition_name(Edition e) {
    switch (e) {
    case FREE:     return "Free";
    case PERSONAL: return "Osobni";
    case ENOASOFT: return "EnoaSoft";
    }
    return "?";
}

bool parse(const char* text, Info& out) {
    out = Info{FREE, true, false, {}, 0, 0, 0, 0, nullptr, false, 0, 0, 0};
    uint8_t blob[BLOB + 8];
    int n = base32_decode(text, blob, sizeof(blob));
    if (n != BLOB) { out.problem = "neplatny format klice"; return false; }
    if (memcmp(blob, "ENL1", 4) || blob[4] != 1) { out.problem = "neznama verze klice"; return false; }
    if (!crypto::ed25519_verify(blob + PAYLOAD, blob, PAYLOAD, PUBLIC_KEY)) {
        out.problem = "neplatny podpis (klic nebyl vydan EnoaSoft)";
        return false;
    }
    uint8_t ed = blob[5];
    if (ed != PERSONAL && ed != ENOASOFT) { out.problem = "neznama edice"; return false; }
    out.seats = (uint16_t)(blob[6] | blob[7] << 8);
    out.issued = rd32(blob + 8);
    out.expires = rd32(blob + 12);
    out.id = rd32(blob + 16) | (uint64_t)rd32(blob + 20) << 32;
    for (int i = 0; i < 31; i++) {
        char c = (char)blob[24 + i];
        if (!c) break;
        out.licensee[i] = (c >= 32 && c < 127) ? c : '?';
    }
    if (out.expires && rtc::unix_time() > out.expires) { out.problem = "licence vyprsela"; return false; }
    out.edition = (Edition)ed;
    out.valid = true;
    return true;
}

void init() {
    info = Info{FREE, false, false, {}, 1, 0, 0, 0, nullptr, false, 0, 0, 0};
    uint8_t* data; uint64_t size;
    if (!vfs::read_all(LICENSE_FILE, &data, &size)) return;
    char* text = (char*)kmalloc(size + 1);
    memcpy(text, data, size); text[size] = 0;
    kfree(data);
    Info parsed;
    parse(text, parsed);
    kfree(text);
    info = parsed;
    if (!info.valid) info.edition = FREE;
    activation::evaluate(info);
}

void refresh() { init(); }

const Info& current() { return info; }

int activate(const char* text, Info* out) {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    Info parsed;
    bool ok = parse(text, parsed);
    if (out) *out = parsed;
    if (!ok) return vfs::E_INVAL;
    // store a normalized copy (trimmed, single line)
    char clean[400]; int n = 0;
    for (const char* p = text; *p && n < (int)sizeof(clean) - 2; p++)
        if (*p != '\n' && *p != '\r' && *p != ' ' && *p != '\t') clean[n++] = *p;
    clean[n++] = '\n';
    vfs::mkdir("/etc");
    bool same = info.valid && info.id == parsed.id;
    int e = vfs::write_all(LICENSE_FILE, clean, n);
    if (e) return e;
    if (!same) activation::license_installed();   // starts the grace period, drops a token of an older license
    init();
    if (out) *out = info;
    return vfs::OK;
}

int deactivate() {
    fs_policy::Grant grant_(fs_policy::LICENSE | fs_policy::SYSTEM);   // maintenance scope for this operation only
    activation::license_removed();
    int e = vfs::unlink(LICENSE_FILE);
    info = Info{FREE, false, false, {}, 1, 0, 0, 0, nullptr, false, 0, 0, 0};
    return e == vfs::E_NOENT ? vfs::OK : e;
}

}
