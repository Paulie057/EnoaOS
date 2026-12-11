// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/drivers/window_stack.h"
#include <cassert>
#include <cstdio>

int main() {
    using wm::Window;
    wm::Stack s;
    assert(s.count()==0 && s.focused()==Window::None);
    assert(!s.activate(Window::Files));
    s.show(Window::Terminal); s.show(Window::Files);
    s.show(Window::Browser); s.show(Window::Settings);
    assert(s.count()==4 && s.focused()==Window::Settings);
    assert(s.at(0)==Window::Terminal && s.at(4)==Window::None);
    for(unsigned i=0;i<100;i++) s.show(Window::Terminal);
    assert(s.count()==4 && s.focused()==Window::Terminal);
    assert(s.at(0)==Window::Files && s.at(2)==Window::Settings);
    s.minimize(Window::Terminal);
    assert(!s.visible(Window::Terminal) && s.opened(Window::Terminal));
    assert(s.focused()==Window::Settings);
    assert(s.activate(Window::Terminal) && s.focused()==Window::Terminal);
    s.close(Window::Terminal);
    assert(!s.opened(Window::Terminal) && !s.activate(Window::Terminal));
    s.minimize_all();
    assert(s.count()==0 && s.focused()==Window::None);
    assert(s.activate(Window::Browser) && s.count()==1);
    s.show(Window::None); s.close(Window::None);
    assert(s.count()==1 && s.focused()==Window::Browser);
    s.show(Window::Assistant);assert(s.count()==2 && s.focused()==Window::Assistant);
    s.minimize(Window::Assistant);assert(s.activate(Window::Assistant));
    s.show(Window::Security);assert(s.count()==3 && s.focused()==Window::Security);
    s.show(Window::Terminal);s.show(Window::Files);s.show(Window::Settings);
    assert(s.count()==6);
    s.show(Window::Tasks);assert(s.count()==7&&s.focused()==Window::Tasks);
    s.close(Window::Tasks);assert(s.count()==6);
    s.close(Window::Security);assert(s.count()==5&&!s.opened(Window::Security));
    s.reset();
    assert(!s.opened(Window::Assistant));
    assert(!s.opened(Window::Browser) && !s.opened(Window::Files));
    assert(s.count()==0);
    std::puts("PASS: window lifetime, z-order, focus, minimize, restore and reset");
}
