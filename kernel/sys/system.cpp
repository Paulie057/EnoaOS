// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "system.h"
#include "fs_policy.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../mm/heap.h"
#include "../version.h"

namespace {
bool live_mode;

const char* parse_num(const char* p, int& out) {
    out = 0;
    while (*p >= '0' && *p <= '9') out = out * 10 + (*p++ - '0');
    return *p == '.' ? p + 1 : p;
}
}

namespace sys_info {

const char* version() { return ENOA_VERSION; }
bool live() { return live_mode; }
void set_live(bool v) { live_mode = v; }

int installed_version(const char* root, char* out, int size) {
    char path[96];
    ksnprintf(path, sizeof(path), "%s/etc/os-release", !strcmp(root, "/") ? "" : root);
    uint8_t* d; uint64_t n;
    if (!vfs::read_all(path, &d, &n)) return vfs::E_NOENT;
    char* text = (char*)kmalloc(n + 1);
    memcpy(text, d, n); text[n] = 0; kfree(d);
    int r = vfs::E_INVAL;
    for (char* line = text; *line;) {
        char* end = line; while (*end && *end != '\n') end++;
        char saved = *end; *end = 0;
        if (!strncmp(line, "VERSION=", 8)) {
            const char* v = line + 8; if (*v == '"') v++;
            int k = 0;
            while (v[k] && v[k] != '"' && k < size - 1) { out[k] = v[k]; k++; }
            out[k] = 0;
            r = vfs::OK;
        }
        *end = saved;
        line = *end ? end + 1 : end;
    }
    kfree(text);
    return r;
}

int write_os_release(const char* root, const char* ver) {
    fs_policy::Grant grant_(fs_policy::SYSTEM | fs_policy::MOUNTS);   // maintenance scope for this operation only
    char dir[96], path[96], text[256];
    const char* r = !strcmp(root, "/") ? "" : root;
    ksnprintf(dir, sizeof(dir), "%s/etc", r);
    ksnprintf(path, sizeof(path), "%s/etc/os-release", r);
    vfs::mkdir(dir);
    int n = ksnprintf(text, sizeof(text),
        "NAME=\"EnoaOS\"\nID=enoaos\nVERSION=\"%s\"\nVERSION_CODENAME=%s\nPRETTY_NAME=\"EnoaOS %s\"\n"
        "HOME_URL=\"https://github.com/Paulie057/EnoaOS\"\n", ver, ENOA_CODENAME, ver);
    return vfs::write_all(path, text, n);
}

int compare_versions(const char* a, const char* b) {
    for (int i = 0; i < 3; i++) {
        int x, y;
        a = parse_num(a, x); b = parse_num(b, y);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

}
