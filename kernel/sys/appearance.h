// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// Wallpaper themes and the license watermark.
namespace appearance {

struct Theme { const char* name; const char* desc; uint32_t top, bottom; };

const Theme* themes(int* count);
const char*  current_theme();
const char* current_login_theme();
int set_login_theme(const char* name);
int import_wallpaper(bool login,const char* path);
int  set_theme(const char* name);   // vfs error, vfs::E_PERM when the edition does not allow it
void apply_at_boot();               // saved theme (if allowed) + watermark
void refresh_watermark();           // call after the license changes
}

// Optional application bundles shipped in /system/bundles, installed to /apps.
namespace bundles {
struct Bundle { char name[32]; bool installed; bool allowed; const char* requires_edition; };
int  list(Bundle* out, int max);
int ensure_layout();                // provision protected application roots
int install(const char* name);      // install trusted native bundle in /Program Files/NAME
int install_local(const char* name,const char* source,bool* installed32=nullptr); // native ELF64/ELF32, no overwrite
}
