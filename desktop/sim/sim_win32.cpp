// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// EnoaOS desktop simulator for Windows: runs the real desktop code
// (kernel/drivers/console.cpp) in a window. Keys go through the same
// keyboard::Keymap as in EnoaOS (scan codes, CZ/US layout, Win and Alt
// shortcuts); the mouse is fed as relative PS/2-style motion.
//
//   EnoaDesktop.exe [width height]      default 1280 x 800
//
// Files shown in the simulator live in "enoa-root" next to the .exe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>
#include "session.h"

// Clock for double-click detection (the kernel provides it in EnoaOS).
extern "C" uint64_t enoa_uptime_ms() { return GetTickCount64(); }

namespace {
unsigned W = 1280, H = 800;
std::vector<uint32_t> pixels;
sim::Session* session;
HWND window;
HHOOK hook;
int last_x = -1, last_y = -1;
uint8_t buttons;
DWORD started;

void feed_scancode(unsigned scan, bool extended, bool release) {
    uint32_t out[2];
    if (extended) session->keymap().feed(0xE0, out);
    unsigned n = session->keymap().feed(uint8_t((scan & 0x7F) | (release ? 0x80 : 0)), out);
    for (unsigned i = 0; i < n; i++) session->key(out[i]);
}

// The Windows key would open the host's Start menu; while the simulator has
// focus it is captured and passed to EnoaOS instead.
LRESULT CALLBACK keyboard_hook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && GetForegroundWindow() == window) {
        auto* k = reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);
        if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
            bool release = wp == WM_KEYUP || wp == WM_SYSKEYUP;
            feed_scancode(k->vkCode == VK_LWIN ? 0x5B : 0x5C, true, release);
            InvalidateRect(window, nullptr, FALSE);
            return 1;
        }
    }
    return CallNextHookEx(hook, code, wp, lp);
}

void pointer(int x, int y) {
    if (last_x < 0) { session->pointer(-4000, -4000, buttons); session->pointer(x, y, buttons); }
    else session->pointer(x - last_x, y - last_y, buttons);
    last_x = x; last_y = y;
}

LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = LONG(W);
        bi.bmiHeader.biHeight = -LONG(H);       // top-down rows
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;    // BGRX, same as enoa::FB_BGRX
        SetDIBitsToDevice(dc, 0, 0, W, H, 0, 0, 0, H, pixels.data(), &bi, DIB_RGB_COLORS);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: pointer(short(LOWORD(lp)), short(HIWORD(lp))); break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_MBUTTONDOWN: case WM_MBUTTONUP:
        buttons = uint8_t(((wp & MK_LBUTTON) ? 1 : 0) | ((wp & MK_RBUTTON) ? 2 : 0) | ((wp & MK_MBUTTON) ? 4 : 0));
        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) SetCapture(hwnd); else if (!buttons) ReleaseCapture();
        // A press or release is a zero-length motion report with new buttons.
        if (last_x < 0) pointer(short(LOWORD(lp)), short(HIWORD(lp)));
        else { pointer(short(LOWORD(lp)), short(HIWORD(lp))); session->pointer(0, 0, buttons); }
        break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP: {
        unsigned scan = (lp >> 16) & 0xFF;
        bool extended = (lp >> 24) & 1, release = msg == WM_KEYUP || msg == WM_SYSKEYUP;
        if (wp == VK_F4 && (GetKeyState(VK_MENU) & 0x8000) && !release) { feed_scancode(0x3E, false, false); break; }  // Alt+F4 stays inside
        feed_scancode(scan, extended, release);
        break;
    }
    case WM_SYSCHAR: case WM_CHAR: return 0;                // text comes from the EnoaOS keymap
    case WM_TIMER: session->tick(GetTickCount() - started); break;
    case WM_KILLFOCUS: buttons = 0; break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    default: return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (session->quit()) DestroyWindow(hwnd);
    else InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 3) { W = unsigned(_wtoi(argv[1])); H = unsigned(_wtoi(argv[2])); }
    if (W < 640) W = 640;
    if (H < 480) H = 480;
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    auto root = std::filesystem::path(exe).parent_path() / "enoa-root";

    pixels.assign(size_t(W) * H, 0);
    enoa::Framebuffer fb{};
    fb.virt = uint64_t(pixels.data()); fb.width = W; fb.height = H; fb.pitch = W * 4; fb.bpp = 32; fb.format = enoa::FB_BGRX;
    console::init(fb);
    sim::Session s(root);
    session = &s;

    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = nullptr;                                   // EnoaOS draws its own pointer
    wc.lpszClassName = L"EnoaDesktopSim";
    RegisterClassW(&wc);
    RECT r{0, 0, LONG(W), LONG(H)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&r, style, FALSE);
    window = CreateWindowW(wc.lpszClassName, L"EnoaOS – simulátor plochy", style, CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top, nullptr, nullptr, instance, nullptr);
    s.begin();
    started = GetTickCount();
    s.tick(0);
    hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_hook, instance, 0);
    SetTimer(window, 1, 50, nullptr);
    ShowWindow(window, show);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    if (hook) UnhookWindowsHookEx(hook);
    return 0;
}
