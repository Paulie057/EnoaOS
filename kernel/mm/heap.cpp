// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "heap.h"
#include "../lib/spinlock.h"
#include "pmm.h"
#include "vmm.h"
#include "../lib/string.h"
#include "../lib/sync.h"
#include "../panic.h"

namespace { SpinLock heap_lock; }   // kmalloc/kfree from any CPU, with or without the big lock

namespace {

constexpr uint64_t MAGIC_USED = 0xE70A11C0E70A11C0ULL;
constexpr uint64_t MAGIC_FREE = 0xE70AF4EEE70AF4EEULL;
constexpr uint64_t MIN_SPLIT  = 32;

struct Block {               // 32 bytes -> payload stays 16-byte aligned
    uint64_t magic;
    uint64_t size;           // payload bytes
    Block*   prev;           // physically previous block
    uint64_t _pad;
    bool is_free() const { return magic == MAGIC_FREE; }
    uint8_t* data() { return (uint8_t*)(this + 1); }
};

uint64_t heap_end;           // first unmapped byte
Block*   first;
Block*   last;
uint64_t alloc_count;

inline Block* next_of(Block* b) {
    auto* n = (Block*)(b->data() + b->size);
    return (uint64_t)n < heap_end ? n : nullptr;
}

void validate(Block* b) {
    if (b->magic != MAGIC_USED && b->magic != MAGIC_FREE)
        panic("heap: poskozena hlavicka bloku %p (magic %lx)", (void*)b, b->magic);
}

bool grow(uint64_t min_bytes) {
    uint64_t bytes = (min_bytes + sizeof(Block) + 0xFFFF) & ~0xFFFFULL;   // 64 KiB steps
    if (heap_end + bytes > vmm::HEAP_BASE + vmm::HEAP_MAX) return false;
    for (uint64_t off = 0; off < bytes; off += 4096) {
        uint64_t p = pmm::alloc_page();
        if (!p || !vmm::map(vmm::kernel_space(), heap_end + off, p, vmm::WRITE | vmm::NX)) return false;
    }
    if (last && last->is_free()) {
        last->size += bytes;
    } else {
        auto* b = (Block*)heap_end;
        *b = Block{MAGIC_FREE, bytes - sizeof(Block), last, 0};
        if (!first) first = b;
        last = b;
    }
    heap_end += bytes;
    return true;
}

void split(Block* b, uint64_t size) {
    if (b->size < size + sizeof(Block) + MIN_SPLIT) return;
    auto* rest = (Block*)(b->data() + size);
    *rest = Block{MAGIC_FREE, b->size - size - sizeof(Block), b, 0};
    b->size = size;
    if (Block* n = next_of(rest)) n->prev = rest; else last = rest;
}

Block* merge_with_next(Block* b) {
    Block* n = next_of(b);
    if (!n || !n->is_free()) return b;
    b->size += sizeof(Block) + n->size;
    if (Block* nn = next_of(b)) nn->prev = b; else last = b;
    return b;
}

} // namespace

namespace heap {

void init() {
    heap_end = vmm::HEAP_BASE;
    if (!grow(64 * 1024)) panic("heap: nelze inicializovat");
}

Stats stats() {
    SpinGuard g(heap_lock);
    Stats s{heap_end - vmm::HEAP_BASE, 0, 0, 0, alloc_count};
    for (Block* b = first; b; b = next_of(b)) {
        s.blocks++;
        (b->is_free() ? s.free : s.used) += b->size;
    }
    return s;
}

bool check() {
    SpinGuard g(heap_lock);
    Block* prev = nullptr;
    for (Block* b = first; b; b = next_of(b)) {
        if (b->magic != MAGIC_USED && b->magic != MAGIC_FREE) return false;
        if (b->prev != prev) return false;
        prev = b;
    }
    return prev == last;
}

}

void* kmalloc(size_t size) {
    if (!size) size = 1;
    size = (size + 15) & ~(size_t)15;
    SpinGuard g(heap_lock);
    for (int attempt = 0; attempt < 2; attempt++) {
        for (Block* b = first; b; b = next_of(b)) {
            validate(b);
            if (!b->is_free() || b->size < size) continue;
            split(b, size);
            b->magic = MAGIC_USED;
            alloc_count++;
            return b->data();
        }
        if (!grow(size)) return nullptr;
    }
    return nullptr;
}

void* kcalloc(size_t n, size_t size) {
    void* p = kmalloc(n * size);
    if (p) memset(p, 0, n * size);
    return p;
}

void kfree(void* p) {
    if (!p) return;
    SpinGuard g(heap_lock);
    auto* b = (Block*)p - 1;
    if (b->magic == MAGIC_FREE) panic("heap: double free %p", p);
    if (b->magic != MAGIC_USED) panic("heap: kfree neplatneho ukazatele %p", p);
    b->magic = MAGIC_FREE;
    alloc_count--;
    b = merge_with_next(b);
    if (b->prev && b->prev->is_free()) merge_with_next(b->prev);
}

void* krealloc(void* p, size_t size) {
    if (!p) return kmalloc(size);
    if (!size) { kfree(p); return nullptr; }
    auto* b = (Block*)p - 1;
    if (b->size >= size) return p;
    void* n = kmalloc(size);
    if (!n) return nullptr;
    memcpy(n, p, b->size);
    kfree(p);
    return n;
}

// ---- C++ allocation operators ----
void* operator new(size_t n)              { void* p = kmalloc(n); if (!p) panic("new: dosla pamet (%lu B)", n); return p; }
void* operator new[](size_t n)            { void* p = kmalloc(n); if (!p) panic("new[]: dosla pamet (%lu B)", n); return p; }
void  operator delete(void* p) noexcept   { kfree(p); }
void  operator delete[](void* p) noexcept { kfree(p); }
void  operator delete(void* p, size_t) noexcept   { kfree(p); }
void  operator delete[](void* p, size_t) noexcept { kfree(p); }

extern "C" void __cxa_pure_virtual() { panic("pure virtual call"); }
