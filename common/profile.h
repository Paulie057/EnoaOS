// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// Stable, language-independent disk names; the desktop presents Czech labels.
// Keep the quick-access keys distinct from global desktop shortcuts.
namespace profile {
constexpr const char* ROOT = "/Users";
constexpr const char* LEGACY_ROOT = "/home";
struct Folder { const char* name; const char* label; unsigned key; };
inline constexpr Folder FOLDERS[] = {
    {"Desktop",   "Plocha",     1},  // Ctrl+A
    {"Documents", "Dokumenty",  6},  // Ctrl+F
    {"Downloads", "Stažené",    7},  // Ctrl+G
    {"Projects",  "Projekty",  12},  // Ctrl+L
    {"Pictures",  "Obrázky",   17},  // Ctrl+Q
    {"Music",     "Hudba",     19},  // Ctrl+S
    {"Videos",    "Videa",     21},  // Ctrl+U
    {"Trash",     "Koš",        0},
    {"Temp",      "Dočasné",    0},
    {"AppData",   "AppData",    0},  // application data, not pinned
};
constexpr unsigned FOLDER_COUNT = sizeof(FOLDERS)/sizeof(FOLDERS[0]);
constexpr unsigned QUICK_COUNT = 7;
}
