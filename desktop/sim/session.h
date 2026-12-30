// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// Desktop session for the PC simulator: the part of kernel/shell.cpp that turns
// desktop events (taskbar, Start, Files, Settings ...) into window updates,
// reimplemented on the host. Files live in a sandbox folder next to the
// simulator, laid out like EnoaOS (/Users/<name>/Desktop ...); the simulator
// never reads or writes anything outside it.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "../../kernel/drivers/console.h"
#include "../../kernel/drivers/keymap.h"

namespace sim {

class Session {
public:
    // root: sandbox folder that plays the EnoaOS root directory.
    explicit Session(std::filesystem::path root, std::string user = "paulie");
    void begin();                        // sign in and show the desktop
    // One key or desktop event, as the kernel shell receives it
    // (characters, control codes, console::DesktopEvent values >= 256).
    void input(int c);
    // A decoded keyboard codepoint from keyboard::Keymap (text, navigation, WM keys).
    void key(uint32_t codepoint);
    void pointer(int dx, int dy, uint8_t buttons);
    void tick(unsigned ms_since_start); // clock, animations; call ~every 50 ms
    bool quit() const { return quit_; }
    keyboard::Keymap& keymap() { return keymap_; }

private:
    void files_show(const std::filesystem::path& dir);
    void files_paint();
    void files_key(int c);
    void files_home();
    void desktop_refresh();
    void action(int event);
    void browser(const char* address);
    void settings();
    void tasks();
    void terminal_key(int c);
    void run(const std::string& line);
    void prompt();
    std::string to_os(const std::filesystem::path& p) const;   // sandbox path -> "/Users/..."
    std::filesystem::path home() const;

    std::filesystem::path root_, files_dir_;
    std::string user_, line_, preview_, message_;
    std::vector<console::FileRow> rows_;
    unsigned selected_ = 0;
    bool editing_ = false;
    std::string entry_;
    keyboard::Keymap keymap_;
    bool quit_ = false;
    unsigned last_minute_ = ~0u;
};

// Creates the sandbox profile (Users/<user>/Desktop, Documents, ...) if missing.
void prepare_sandbox(const std::filesystem::path& root, const std::string& user);

}
