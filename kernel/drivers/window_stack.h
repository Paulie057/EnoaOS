// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Fixed-capacity, allocation-free window stack. Geometry and painting belong
// to the desktop adapter; this model owns lifetime, visibility and focus.
namespace wm {
enum class Window : uint8_t { Terminal, Files, Browser, Settings, Assistant, Security, Tasks, Updates, None };
constexpr unsigned CAPACITY = 8;
class Stack {
    Window order_[CAPACITY]{};
    unsigned count_=0;
    unsigned opened_=0;
    static constexpr bool valid(Window w) { return unsigned(w)<CAPACITY; }
    static constexpr unsigned bit(Window w) { return 1u<<unsigned(w); }
    void remove(Window w) {
        for(unsigned i=0;i<count_;i++) if(order_[i]==w) {
            for(unsigned j=i+1;j<count_;j++) order_[j-1]=order_[j];
            --count_; return;
        }
    }
public:
    void reset() { count_=opened_=0; }
    unsigned count() const { return count_; }
    Window at(unsigned i) const { return i<count_?order_[i]:Window::None; }
    Window focused() const { return count_?order_[count_-1]:Window::None; }
    bool opened(Window w) const { return valid(w) && (opened_&bit(w)); }
    bool visible(Window w) const {
        for(unsigned i=0;i<count_;i++) if(order_[i]==w) return true;
        return false;
    }
    void show(Window w) {
        if(!valid(w)) return;
        remove(w);
        opened_|=bit(w);
        order_[count_++]=w;
    }
    bool activate(Window w) {
        if(!opened(w)) return false;
        show(w); return true;
    }
    void minimize(Window w) { remove(w); }
    void minimize_all() { count_=0; }
    void close(Window w) {
        if(!valid(w)) return;
        remove(w); opened_&=~bit(w);
    }
};
}
