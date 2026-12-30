// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../../common/bootinfo.h"
#include "../../common/wallpaper_bmp.h"

// Text console drawn on the linear framebuffer with an 8x16 bitmap font.
// Row 0 is a status bar; rows 1..N scroll. The console keeps a cell grid so it
// can repaint itself (wallpaper changes, watermark overlay).
namespace console {
void init(const enoa::Framebuffer& fb);
void putc(char c);
void write(const char* s);
void clear();
void set_fg(uint32_t rgb);
void set_status(const char* left, const char* right);
void draw_cursor(bool on);
bool program_hid_cursor();             // a full-screen program left the cursor hidden
void reset_attributes();                 // drop ANSI colors/modes a program left set
uint32_t cols();
uint32_t rows();

// Background ("wallpaper"): vertical gradient from top to bottom colour.
void set_wallpaper(uint32_t top, uint32_t bottom);
void set_login_wallpaper(uint32_t top,uint32_t bottom);
void set_wallpaper_image(bool login,const wallpaper_bmp::Image& image);
void repaint();
bool animation_pending(); // true only while a visual transition needs frames
void animation_tick(); // bounded GUI animation step; call from kernel thread under guard

// Semi-transparent text in the bottom-right corner that survives scrolling
// (used for the "Activate EnoaOS" watermark). nullptr lines = no watermark.
void set_watermark(const char* line1, const char* line2);

// Retained desktop windows, wallpaper and a keyboard panel.
// Call layout mutations with interrupts disabled, like other console drawing.
// Switching between desktop and full-screen console clears the terminal.
void set_desktop(bool enabled);
bool desktop_enabled();
void set_terminal_title(const char* title); // retained terminal window title
void show_terminal(bool visible); // false = show desktop (minimize all)
bool terminal_visible();
enum class Overlay { None, Start, Settings, Login, Update, Files, Browser, Wizard, Assistant, Security, Tasks, Startup, Updates };
Overlay overlay();
// Restore an existing app without replacing its retained content.
bool activate_window(Overlay app);
void minimize_focused();
void toggle_maximize_focused(); // retain normal bounds; maximize inside workspace
void close_focused();
void toggle_start();
bool dismiss_context_menu();
enum class SecurityResult { NotScanned, TestMatch, NoKnownMatch, Error, Scanning };
void show_security(SecurityResult result,const char* path="");
// Aktualizace window (system updates): the shell fills it, buttons return UpdatesCheck/Download/Channel
struct UpdateView {
    char installed[16], track[8], policy[8], available[16], staged[16], key[24];
    char status[120], notes[200];
    bool admin, busy, report, custom;
    unsigned progress;                     // 0..100 while downloading
};
void show_updates(const UpdateView& view);
bool updates_visible();
constexpr unsigned TASK_ROWS_MAX=128;
struct TaskRow { char id[24], name[24], state[16], cpu_ms[24]; bool kernel; };
struct TaskSnapshot {
    TaskRow rows[TASK_ROWS_MAX]; unsigned count, cpu_percent; bool cpu_valid;
    uint64_t ram_used, ram_total;
    char memory[48], cpu[24];
};
void show_tasks();
void set_tasks(const TaskSnapshot& snapshot);
void show_assistant(const char* question,const char* answer);
void show_settings(const char* layout, const char* wallpaper, const char* edition, const char* version="");
void show_personalization(const char* desktop_theme,const char* login_theme,const char* message,const char* path=nullptr);
bool personalization_open();
void select_item(unsigned index);
unsigned selected_item();
void show_login(const char* username, unsigned password_chars, bool password_field, const char* message);
void show_update(const char* message);
constexpr unsigned STARTUP_FRAMES=12;
void show_startup(bool welcome,unsigned frame); // visual boot or authenticated welcome

// raw pixel access (programs, future GUI)
void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb);
uint32_t width();
uint32_t height();
}

namespace console {
struct FileRow { char name[128];bool dir; };
// Desktop file snapshot: shell owns VFS access, renderer only owns copied rows.
constexpr unsigned DESKTOP_ITEMS_MAX=32;
enum DesktopEvent : int { DesktopOpen=256, DesktopFolder, DesktopNewFolder, DesktopRefresh, DesktopTrash, DesktopTemp, FileTrash, FileRestore, FileDelete, FileClear, DesktopPrograms, DesktopProgramData, AssistantOpen, AssistantVersion, AssistantMemory, AssistantProject, SecurityScan, SecurityOpen, TasksOpen, FilesList, UpdatesCheck, UpdatesDownload, UpdatesChannel, UpdatesOpen };
void set_desktop_items(const FileRow* rows,unsigned count);
bool take_desktop_item(FileRow& row);
void show_files(const char* path,const FileRow* rows,unsigned count,unsigned selected,const char* preview,const char* message,const char* input=nullptr,bool profile_home=false,bool trash_view=false,bool temp_view=false);
struct FilesHome { unsigned folders; uint64_t total,free; char capacity[64]; };
void show_files_home(const FilesHome& info);
bool files_home_visible();
unsigned picked_file();
void set_file_icon_view(bool enabled);
int pointer_event(int dx,int dy,uint8_t buttons);
// Window-manager shortcut (keyboard::KEY_WM_*): acts on the desktop; returns a
// key for the shell when it must launch something (Win+E -> Files), else 0.
int wm_command(uint32_t key);
void pointer_enable();
void set_input_layout(bool cz);
bool browser_can_scroll();
void set_indicators(const char* network,const char* clock);
void set_tray(const char* date,bool wireless_detected,bool audio_ready);
void show_browser(const char* address,const char* body,const char* footer,bool editing,unsigned scroll);

}

namespace console {
// Strings remain valid until the caller closes or replaces this modal.
void wizard(const char* app,const char* title,const char* value,const char* action,
            bool choices,int layout=-1,int theme=0,bool palette=false);
void installer_shortcut(bool live);
}
