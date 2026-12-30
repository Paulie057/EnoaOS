// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "session.h"
#include "../../common/profile.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>

namespace fs = std::filesystem;

namespace sim {

namespace {
const char* VERSION_LABEL = "0.9.0 Genesis (simulátor)";

void copy_name(char* out, size_t size, const std::string& name) {
    std::snprintf(out, size, "%s", name.c_str());
}
std::string utf8_name(const fs::path& p) {
    auto u = p.filename().u8string();
    return std::string(u.begin(), u.end());
}
}

void prepare_sandbox(const fs::path& root, const std::string& user) {
    std::error_code ec;
    auto home = root / "Users" / user;
    for (const auto& folder : profile::FOLDERS) fs::create_directories(home / folder.name, ec);
    auto welcome = home / "Desktop" / "Vitejte.txt";
    if (!fs::exists(welcome, ec)) {
        std::ofstream out(welcome, std::ios::binary);
        out << "Vítejte v simulátoru plochy EnoaOS.\n\n"
               "Tahle složka je pískoviště: simulátor nesahá mimo ni.\n"
               "Win (nebo F1) otevře Start, Win+E Soubory, Alt+Tab přepíná okna.\n";
    }
    fs::create_directories(home / "Projects" / "demo-web", ec);
    auto index = home / "Projects" / "demo-web" / "index.html";
    if (!fs::exists(index, ec)) std::ofstream(index, std::ios::binary) << "<h1>Ahoj z EnoaOS</h1>\n";
}

Session::Session(fs::path root, std::string user) : root_(std::move(root)), user_(std::move(user)) {
    prepare_sandbox(root_, user_);
    files_dir_ = home();
}

fs::path Session::home() const { return root_ / "Users" / user_; }

std::string Session::to_os(const fs::path& p) const {
    std::error_code ec;
    auto rel = fs::relative(p, root_, ec);
    std::string out = "/";
    if (ec || rel.empty() || rel == ".") return out;
    auto u = rel.generic_u8string();
    out += std::string(u.begin(), u.end());
    return out;
}

void Session::begin() {
    console::set_status("EnoaOS EnoaSoft | CZ", "simulátor");
    console::set_watermark(nullptr, nullptr);
    console::set_indicators("Ethernet", "--:--");
    console::show_login(user_.c_str(), 0, false, "");
    console::set_desktop(true);
    console::pointer_enable();
    desktop_refresh();
    console::show_terminal(true);
    console::write("Ahoj ");
    console::write(user_.c_str());
    console::write("! Tohle je simulátor plochy EnoaOS.\n"
                   "Příkazy: help, ls, files, start, settings, web, tasks, clear, exit.\n\n");
    prompt();
}

void Session::prompt() {
    std::string p = user_ + "@enoaos " + to_os(home()) + " > ";
    console::write(p.c_str());
}

void Session::tick(unsigned) {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    unsigned minute = unsigned(tm.tm_hour * 60 + tm.tm_min);
    if (minute != last_minute_) {
        last_minute_ = minute;
        char clock[16], date[16];
        std::snprintf(clock, sizeof clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
        std::snprintf(date, sizeof date, "%d.%d.%d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
        console::set_indicators("Ethernet", clock);
        console::set_tray(date, false, false);
    }
    if (console::animation_pending()) console::animation_tick();
}

void Session::pointer(int dx, int dy, uint8_t buttons) {
    int c = console::pointer_event(dx, dy, buttons);
    if (c) input(c);
}

void Session::key(uint32_t cp) {
    if (keyboard::is_wm_key(cp)) {
        int c = console::wm_command(cp);
        if (c) input(c);
        return;
    }
    switch (cp) {                                         // navigation keys as the shell sees them
    case keyboard::KEY_UP: input(16); return;
    case keyboard::KEY_DOWN: input(14); return;
    case keyboard::KEY_LEFT: case keyboard::KEY_RIGHT:
    case keyboard::KEY_HOME: case keyboard::KEY_END: case keyboard::KEY_INSERT:
    case keyboard::KEY_PAGE_UP: case keyboard::KEY_PAGE_DOWN: return;
    case keyboard::KEY_DELETE: input(console::FileTrash); return;
    }
    if (cp >= 0xF700 && cp < 0xF800) return;
    if (cp < 128) { input(int(cp)); return; }
    // Non-ASCII text (Czech letters) goes to the terminal only.
    if (console::overlay() == console::Overlay::None || console::terminal_visible()) {
        if (!console::terminal_visible()) console::show_terminal(true);
        char text[8]{};
        unsigned n = 0;
        if (cp < 0x800) { text[n++] = char(0xC0 | (cp >> 6)); text[n++] = char(0x80 | (cp & 63)); }
        else { text[n++] = char(0xE0 | (cp >> 12)); text[n++] = char(0x80 | ((cp >> 6) & 63)); text[n++] = char(0x80 | (cp & 63)); }
        line_ += text;
        console::write(text);
    }
}

// ------------------------------------------------------------------ files
void Session::files_show(const fs::path& dir) {
    files_dir_ = dir;
    rows_.clear();
    selected_ = 0;
    preview_.clear();
    editing_ = false;
    message_ = "Ctrl+O složka | Backspace nahoru | Enter otevřít";
    std::error_code ec;
    std::vector<std::pair<bool, std::string>> items;
    for (const auto& e : fs::directory_iterator(dir, ec)) items.push_back({e.is_directory(ec), utf8_name(e.path())});
    std::sort(items.begin(), items.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    for (auto& [dir_flag, name] : items) {
        if (rows_.size() >= 128) break;
        console::FileRow row{};
        copy_name(row.name, sizeof row.name, name);
        row.dir = dir_flag;
        rows_.push_back(row);
    }
    if (ec) message_ = "Složku nelze přečíst";
    files_paint();
}

void Session::files_paint() {
    std::string path = to_os(files_dir_);
    bool profile_home = files_dir_ == home();
    bool trash = files_dir_ == home() / "Trash", temp = files_dir_ == home() / "Temp";
    console::show_files(path.c_str(), rows_.data(), unsigned(rows_.size()), selected_, preview_.c_str(), message_.c_str(),
                        editing_ ? entry_.c_str() : nullptr, profile_home, trash, temp);
}

void Session::files_home() {
    if (console::activate_window(console::Overlay::Files)) return;
    files_show(home());
    console::FilesHome info{};
    for (unsigned i = 0; i < profile::QUICK_COUNT; i++)
        if (fs::is_directory(home() / profile::FOLDERS[i].name)) info.folders |= 1u << i;
    std::error_code ec;
    auto space = fs::space(root_, ec);
    if (!ec) {
        info.total = space.capacity;
        info.free = space.available;
        std::snprintf(info.capacity, sizeof info.capacity, "%llu MiB volných z %llu MiB",
                      (unsigned long long)(info.free >> 20), (unsigned long long)(info.total >> 20));
    }
    console::show_files_home(info);
}

void Session::files_key(int c) {
    if (editing_) {
        if (c == 27) { editing_ = false; files_paint(); return; }
        if (c == '\b') { if (!entry_.empty()) entry_.pop_back(); files_paint(); return; }
        if (c == '\n') {
            std::error_code ec;
            if (!entry_.empty() && entry_ != "." && entry_ != ".." && fs::create_directory(files_dir_ / entry_, ec)) files_show(files_dir_);
            else { message_ = "Složku nelze vytvořit"; editing_ = false; files_paint(); }
            return;
        }
        if (c >= 32 && c < 127 && !std::strchr("/\\:*?\"<>|", c) && entry_.size() < 100) { entry_ += char(c); files_paint(); }
        return;
    }
    if (console::files_home_visible()) {
        bool allowed = c == 23 || c == 24 || c == 27 || c == '\b' || c == 18;
        for (const auto& f : profile::FOLDERS) if (f.key && c == int(f.key)) allowed = true;
        if (!allowed) return;
    }
    if (c == 23) { files_show(home()); return; }
    if (c == 24) { files_show(root_); return; }
    for (const auto& f : profile::FOLDERS)
        if (f.key && c == int(f.key)) { files_show(home() / f.name); return; }
    if (c == 15) { editing_ = true; entry_.clear(); files_paint(); return; }
    if (c == 27) { console::minimize_focused(); return; }
    if (c == 25) { selected_ = console::picked_file(); files_paint(); return; }
    if (c == 18) { files_show(files_dir_); return; }
    if (c == 16 && selected_) { --selected_; files_paint(); return; }
    if (c == 14 && selected_ + 1 < rows_.size()) { ++selected_; files_paint(); return; }
    if (c == '\b') {
        if (!preview_.empty()) { preview_.clear(); files_paint(); return; }
        if (files_dir_ != root_) files_show(files_dir_.parent_path());
        return;
    }
    if (c == '\n' && selected_ < rows_.size()) {
        auto target = files_dir_ / fs::path(reinterpret_cast<const char8_t*>(rows_[selected_].name));
        if (rows_[selected_].dir) { files_show(target); return; }
        std::ifstream in(target, std::ios::binary);
        char buf[4096]{};
        in.read(buf, sizeof buf - 1);
        std::string text(buf, size_t(in.gcount()));
        bool binary = std::any_of(text.begin(), text.end(), [](char ch) { return uint8_t(ch) < 32 && ch != '\n' && ch != '\r' && ch != '\t'; });
        if (binary) { preview_.clear(); message_ = "Binární soubor: bez textového náhledu"; }
        else preview_ = text;
        files_paint();
    }
}

void Session::desktop_refresh() {
    std::vector<console::FileRow> items;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(home() / "Desktop", ec)) {
        if (items.size() >= console::DESKTOP_ITEMS_MAX) break;
        console::FileRow row{};
        copy_name(row.name, sizeof row.name, utf8_name(e.path()));
        row.dir = e.is_directory(ec);
        items.push_back(row);
    }
    console::set_desktop_items(items.data(), unsigned(items.size()));
}

// ------------------------------------------------------------- other apps
void Session::browser(const char* address) {
    const char* body = std::strcmp(address, "enoa:sit") == 0
        ? "Síť\n\nSimulátor nemá skutečnou síťovou kartu.\nStav: Ethernet (simulovaný), DHCP: 10.0.2.15"
        : "Enoa Web\n\nV simulátoru se stránky nestahují. Prohlížeč bude samostatná aplikace\n(fáze 2 architektury plochy, viz docs/DESKTOP_ARCHITECTURE.md).";
    console::show_browser(address, body, "Simulátor: bez sítě", false, 0);
}

void Session::settings() { console::show_settings(keymap_.layout() == keyboard::Layout::CZ ? "CZ" : "US", "aurora", "EnoaSoft", VERSION_LABEL); }

void Session::tasks() {
    console::show_tasks();
    static console::TaskSnapshot snap{};
    const char* names[][3] = {{"1", "kernel", "běží"}, {"2", "desktop", "běží"}, {"3", "shell", "čeká"}};
    snap.count = 3;
    for (unsigned i = 0; i < 3; i++) {
        auto& r = snap.rows[i];
        std::snprintf(r.id, sizeof r.id, "%s", names[i][0]);
        std::snprintf(r.name, sizeof r.name, "%s", names[i][1]);
        std::snprintf(r.state, sizeof r.state, "%s", names[i][2]);
        std::snprintf(r.cpu_ms, sizeof r.cpu_ms, "%u", 10 + i * 7);
        r.kernel = i == 0;
    }
    snap.cpu_percent = 3;
    snap.cpu_valid = true;
    console::set_tasks(snap);
}

void Session::action(int event) {
    if (event == console::FilesList) { files_show(home()); return; }
    if (event == console::TasksOpen) { tasks(); return; }
    if (event == console::SecurityOpen) { console::show_security(console::SecurityResult::NotScanned); return; }
    if (event == console::AssistantOpen) {
        if (!console::activate_window(console::Overlay::Assistant))
            console::show_assistant("", "Ahoj, jsem EnoaK. V simulátoru umím jen pozdravit.");
        return;
    }
    if (event == console::DesktopRefresh) { desktop_refresh(); return; }
    if (event == console::DesktopTrash) { files_show(home() / "Trash"); return; }
    if (event == console::DesktopTemp) { files_show(home() / "Temp"); return; }
    if (event == console::DesktopFolder || event == console::DesktopNewFolder) {
        files_show(home() / "Desktop");
        if (event == console::DesktopNewFolder) files_key(15);
        return;
    }
    if (event == console::DesktopOpen) {
        console::FileRow picked{};
        if (!console::take_desktop_item(picked)) return;
        files_show(home() / "Desktop");
        for (unsigned i = 0; i < rows_.size(); i++)
            if (!std::strcmp(rows_[i].name, picked.name)) { selected_ = i; files_key('\n'); return; }
        return;
    }
    if (event == console::FileTrash || event == console::FileRestore || event == console::FileDelete || event == console::FileClear) {
        message_ = "Simulátor zatím soubory nemaže ani nepřesouvá.";
        files_paint();
        return;
    }
    if (event >= console::UpdatesCheck && event <= console::UpdatesOpen) {
        console::UpdateView view{};
        console::show_updates(view);
    }
}

// --------------------------------------------------------------- terminal
void Session::run(const std::string& line) {
    std::string cmd = line, arg;
    auto space = line.find(' ');
    if (space != std::string::npos) { cmd = line.substr(0, space); arg = line.substr(space + 1); }
    if (cmd.empty()) {}
    else if (cmd == "help") console::write("help ls files start settings web tasks clear exit\n");
    else if (cmd == "ls") {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(home(), ec)) { console::write(utf8_name(e.path()).c_str()); console::write("  "); }
        console::write("\n");
    } else if (cmd == "clear") console::clear();
    else if (cmd == "files") files_home();
    else if (cmd == "start") console::toggle_start();
    else if (cmd == "settings") settings();
    else if (cmd == "web") browser(arg.empty() ? "enoa:start" : arg.c_str());
    else if (cmd == "tasks") tasks();
    else if (cmd == "exit") quit_ = true;
    else { console::write(cmd.c_str()); console::write(": příkaz v simulátoru neexistuje\n"); }
    if (!quit_) prompt();
}

void Session::terminal_key(int c) {
    if (c == 4 || c == 27) { console::minimize_focused(); return; }
    if (c == 20) { console::show_terminal(true); return; }
    if (!console::terminal_visible()) { console::show_terminal(true); if (c == '\n') return; }
    if (c == '\n') { console::write("\n"); std::string l = line_; line_.clear(); run(l); return; }
    if (c == '\b') {
        if (line_.empty()) return;
        size_t n = line_.size() - 1;
        while (n && (uint8_t(line_[n]) & 0xC0) == 0x80) --n;   // whole UTF-8 character
        line_.erase(n);
        console::write("\b \b");
        return;
    }
    if (c == 12) { console::clear(); prompt(); console::write(line_.c_str()); return; }
    if (c >= 32 && c < 127) { line_ += char(c); char s[2] = {char(c), 0}; console::write(s); }
}

// ------------------------------------------------------- desktop_input()
void Session::input(int c) {
    using console::Overlay;
    if (c == 27 && console::dismiss_context_menu()) return;
    if (c >= 256) { action(c); return; }
    if (c == 5) {
        console::show_terminal(true);
        console::write("\nEnoa Studio bude samostatná aplikace (fáze 2). V simulátoru se nespouští.\n");
        prompt();
        return;
    }
    if (c == 2) { browser("enoa:start"); return; }
    if (c == 29) { browser("enoa:sit"); return; }
    if (console::overlay() == Overlay::Browser && c != 20 && c != 4 && c != 31 && c != 30 && c != 28) {
        if (c == 27) console::minimize_focused();
        return;
    }
    if (c == 28) { files_home(); return; }
    if (console::overlay() == Overlay::Files && c != 20 && c != 31 && c != 30) { files_key(c); return; }
    if (c == 31) { console::toggle_start(); return; }
    if (c == 30) { settings(); return; }
    Overlay view = console::overlay();
    if ((view == Overlay::Assistant || view == Overlay::Security) && c != 4 && c != 20) {
        if (c == 27) console::minimize_focused();
        return;
    }
    if (view == Overlay::None || c == 4 || c == 20) { terminal_key(c); return; }
    if (c == 27 && console::personalization_open()) { settings(); return; }
    if (c == 27) { console::minimize_focused(); return; }
    unsigned index = console::selected_item();
    if (view == Overlay::Tasks || view == Overlay::Updates) return;
    unsigned count = view == Overlay::Start ? (console::width() >= 640 && console::height() >= 500 ? 10 : 9)
                                            : (console::personalization_open() ? 4 : 3);
    if (c == 16 || c == 14 || c == '\t') { console::select_item((index + (c == 16 ? count - 1 : 1)) % count); return; }
    if (c != '\n') return;
    if (view == Overlay::Start) {
        switch (index) {
        case 0: console::show_terminal(true); return;
        case 1: settings(); return;
        case 2: console::show_terminal(true); console::write("\nOdhlášení: v simulátoru zůstáváš přihlášený.\n"); prompt(); return;
        case 3: quit_ = true; return;                       // Vypnout closes the simulator
        case 4: files_home(); return;
        case 5: browser("enoa:start"); return;
        case 6: action(console::AssistantOpen); return;
        case 7: input(5); return;
        case 8: action(console::SecurityOpen); return;
        case 9: tasks(); return;
        }
    } else if (console::personalization_open()) {
        console::show_personalization("aurora", "aurora", "Tapety v simulátoru nejdou měnit");
    } else if (index == 0) {
        bool cz = keymap_.layout() != keyboard::Layout::CZ;
        keymap_.set_layout(cz ? keyboard::Layout::CZ : keyboard::Layout::US);
        console::set_input_layout(cz);
        settings();
    } else if (index == 2) action(console::UpdatesOpen);
    else console::show_personalization("aurora", "aurora", "");
}

}
