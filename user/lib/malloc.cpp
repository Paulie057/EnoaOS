// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// User-space allocator on top of the BRK system call.
//
// Blocks carry a header and a footer (size | used bit) so neighbours can be
// merged in O(1). Free blocks sit in segregated, doubly linked lists: exact
// 16-byte classes up to 1 KiB, then one list per power of two. Payloads are
// 16-byte aligned. Processes are single-threaded, so there is no lock.
#include "enoa.h"

namespace {

constexpr size_t ALIGN = 16, HDR = 8, MIN_BLOCK = 32, GROW = 256 * 1024;
constexpr int SMALL_BINS = 65, BINS = SMALL_BINS + 40;

struct Free { Free* next; Free* prev; };   // lives in the payload of a free block

uint8_t* heap_lo;                           // first block header
uint8_t* heap_hi;                           // epilogue header (size 0, used)
Free* bins[BINS];

inline size_t& head_of(uint8_t* b) { return *(size_t*)b; }
inline size_t size_of(uint8_t* b) { return head_of(b) & ~(size_t)15; }
inline bool used(uint8_t* b) { return head_of(b) & 1; }
inline void mark(uint8_t* b, size_t size, bool in_use) {
    head_of(b) = size | in_use;
    *(size_t*)(b + size - HDR) = size | in_use;
}
inline Free* node(uint8_t* b) { return (Free*)(b + HDR); }
inline uint8_t* block(void* payload) { return (uint8_t*)payload - HDR; }

int bin_for(size_t size) {
    if (size <= 1024) return (int)(size / 16);
    int b = SMALL_BINS;
    for (size_t s = 2048; s < size && b < BINS - 1; s <<= 1) b++;
    return b;
}

void push(uint8_t* b) {
    int i = bin_for(size_of(b));
    Free* n = node(b);
    n->prev = nullptr; n->next = bins[i];
    if (bins[i]) bins[i]->prev = n;
    bins[i] = n;
}

void unlink(uint8_t* b) {
    Free* n = node(b);
    if (n->prev) n->prev->next = n->next; else bins[bin_for(size_of(b))] = n->next;
    if (n->next) n->next->prev = n->prev;
}

// Merges a free, unlisted block with free neighbours; returns the result.
uint8_t* coalesce(uint8_t* b) {
    uint8_t* next = b + size_of(b);
    if (next < heap_hi && !used(next)) { unlink(next); mark(b, size_of(b) + size_of(next), false); }
    if (b > heap_lo) {
        size_t prev_tag = *(size_t*)(b - HDR);
        if (!(prev_tag & 1)) {
            uint8_t* prev = b - (prev_tag & ~(size_t)15);
            unlink(prev);
            mark(prev, size_of(prev) + size_of(b), false);
            b = prev;
        }
    }
    return b;
}

bool grow(size_t need) {
    size_t amount = need + 2 * HDR > GROW ? (need + 2 * HDR + GROW - 1) / GROW * GROW : GROW;
    if (!heap_lo) {
        uint64_t start = (uint64_t)enoa::brk(0);
        uint64_t base = (start + 15) & ~15ULL;
        base += 8;                                          // headers at 8 mod 16 -> payloads 16-aligned
        uint64_t end = base + amount + HDR;
        if ((uint64_t)enoa::brk(end) != end) return false;
        heap_lo = (uint8_t*)base;
        mark(heap_lo, amount, false);
        heap_hi = heap_lo + amount;
        head_of(heap_hi) = 1;                               // epilogue
        push(heap_lo);
        return true;
    }
    uint64_t old_end = (uint64_t)heap_hi + HDR;
    if ((uint64_t)enoa::brk(old_end + amount) != old_end + amount) return false;
    uint8_t* b = heap_hi;                                   // the old epilogue becomes a free block
    mark(b, amount, false);
    heap_hi = b + amount;
    head_of(heap_hi) = 1;
    push(coalesce(b));
    return true;
}

size_t block_size(size_t n) {
    size_t s = (n + 2 * HDR + ALIGN - 1) & ~(ALIGN - 1);
    return s < MIN_BLOCK ? MIN_BLOCK : s;
}

// Carves `size` bytes out of the free block b (already unlinked), returns b in use.
uint8_t* place(uint8_t* b, size_t size) {
    size_t have = size_of(b);
    if (have - size >= MIN_BLOCK) {
        mark(b, size, true);
        uint8_t* rest = b + size;
        mark(rest, have - size, false);
        push(rest);
    } else mark(b, have, true);
    return b;
}

uint8_t* find(size_t size) {
    for (int i = bin_for(size); i < BINS; i++)
        for (Free* n = bins[i]; n; n = n->next) {
            uint8_t* b = (uint8_t*)n - HDR;
            if (size_of(b) >= size) { unlink(b); return b; }
        }
    return nullptr;
}

} // namespace

extern "C" {

void* malloc(size_t n) {
    if (n > (1ULL << 40)) return nullptr;
    size_t size = block_size(n);
    uint8_t* b = find(size);
    if (!b) { if (!grow(size)) return nullptr; b = find(size); if (!b) return nullptr; }
    return place(b, size) + HDR;
}

void free(void* p) {
    if (!p) return;
    uint8_t* b = block(p);
    mark(b, size_of(b), false);
    push(coalesce(b));
}

void* calloc(size_t count, size_t size) {
    if (size && count > (size_t)-1 / size) return nullptr;
    void* p = malloc(count * size);
    if (p) memset(p, 0, count * size);
    return p;
}

void* realloc(void* p, size_t n) {
    if (!p) return malloc(n);
    if (!n) { free(p); return nullptr; }
    uint8_t* b = block(p);
    size_t size = block_size(n), have = size_of(b);
    if (size <= have) {                                     // shrink in place
        if (have - size >= MIN_BLOCK) {
            mark(b, size, true);
            uint8_t* rest = b + size;
            mark(rest, have - size, false);
            push(coalesce(rest));
        }
        return p;
    }
    uint8_t* next = b + have;                               // grow into a free neighbour
    if (next < heap_hi && !used(next) && have + size_of(next) >= size) {
        unlink(next);
        size_t total = have + size_of(next);
        mark(b, total, true);
        if (total - size >= MIN_BLOCK) {
            mark(b, size, true);
            uint8_t* rest = b + size;
            mark(rest, total - size, false);
            push(rest);
        }
        return p;
    }
    void* q = malloc(n);
    if (!q) return nullptr;
    memcpy(q, p, have - 2 * HDR);
    free(p);
    return q;
}

}

void* operator new(size_t n) { return malloc(n); }
void* operator new[](size_t n) { return malloc(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }
