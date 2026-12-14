// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "json.h"
#include "print.h"
#include "string.h"

namespace {

// value start of "key" at nesting depth 1, or nullptr
const char* find(const char* t, const char* key) {
    size_t kl = strlen(key);
    int depth = 0;
    bool in_string = false;
    for (const char* p = t; *p; p++) {
        if (in_string) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') in_string = false;
            continue;
        }
        if (*p == '{' || *p == '[') { depth++; continue; }
        if (*p == '}' || *p == ']') { depth--; continue; }
        if (*p != '"') continue;
        if (depth == 1 && !strncmp(p + 1, key, kl) && p[1 + kl] == '"') {
            const char* q = p + 2 + kl;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if (*q != ':') { in_string = false; continue; }
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            return q;
        }
        in_string = true;
    }
    return nullptr;
}

}

namespace json {

bool get_string(const char* t, const char* key, char* out, size_t size) {
    const char* v = find(t, key);
    if (!v || *v != '"' || !size) return false;
    size_t n = 0;
    for (v++; *v && *v != '"'; v++) {
        char c = *v;
        if (c == '\\') {
            v++;
            switch (*v) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case '"': case '\\': case '/': c = *v; break;
            default: return false;                     // \uXXXX etc. not needed by EnoaOS services
            }
        }
        if (n + 1 >= size) return false;
        out[n++] = c;
    }
    if (*v != '"') return false;
    out[n] = 0;
    return true;
}

bool get_u64(const char* t, const char* key, uint64_t* out) {
    const char* v = find(t, key);
    if (!v || *v < '0' || *v > '9') return false;
    uint64_t x = 0;
    for (; *v >= '0' && *v <= '9'; v++) {
        if (x > (~0ULL - 9) / 10) return false;
        x = x * 10 + (uint64_t)(*v - '0');
    }
    *out = x;
    return true;
}

bool get_bool(const char* t, const char* key, bool* out) {
    const char* v = find(t, key);
    if (!v) return false;
    if (!strncmp(v, "true", 4)) { *out = true; return true; }
    if (!strncmp(v, "false", 5)) { *out = false; return true; }
    return false;
}

bool has(const char* t, const char* key) { return find(t, key) != nullptr; }

bool get_object(const char* t, const char* key, char* out, size_t size) {
    const char* v = find(t, key);
    if (!v || *v != '{' || !size) return false;
    int depth = 0; bool in_string = false;
    const char* p = v;
    for (; *p; p++) {
        if (in_string) { if (*p == '\\' && p[1]) { p++; continue; } if (*p == '"') in_string = false; continue; }
        if (*p == '"') in_string = true;
        else if (*p == '{' || *p == '[') depth++;
        else if ((*p == '}' || *p == ']') && --depth == 0) { p++; break; }
    }
    if (depth) return false;
    size_t n = (size_t)(p - v);
    if (n + 1 > size) return false;
    memcpy(out, v, n); out[n] = 0;
    return true;
}

bool array_object(const char* t, const char* key, size_t index, char* out, size_t size) {
    const char* v = find(t, key);
    if (!v || *v != '[' || !size) return false;
    size_t seen = 0;
    const char* p = v + 1;
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',') p++;
        if (*p != '{') return false;                       // end of array, or not an object
        const char* start = p;
        int depth = 0;
        bool in_string = false;
        for (; *p; p++) {
            if (in_string) {
                if (*p == '\\' && p[1]) { p++; continue; }
                if (*p == '"') in_string = false;
                continue;
            }
            if (*p == '"') in_string = true;
            else if (*p == '{' || *p == '[') depth++;
            else if ((*p == '}' || *p == ']') && --depth == 0) { p++; break; }
        }
        if (depth) return false;                           // truncated
        if (seen++ == index) {
            size_t n = (size_t)(p - start);
            if (n + 1 > size) return false;
            memcpy(out, start, n);
            out[n] = 0;
            return true;
        }
    }
}

}
