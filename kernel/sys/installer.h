// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>
#include "../drivers/block.h"

// Installs the running live system (ISO) onto a disk.
namespace installer {

struct Target {
    BlockDevice* disk;
    bool         has_enoaos;        // an existing installation was found
    char         version[16];       // its version
};

int  find_targets(Target* out, int max);            // whole SATA disks
int  install_clean(BlockDevice* disk,const char* language=nullptr,const char* keymap=nullptr);               // erases the disk: GPT + FAT32 + system files
int  upgrade(BlockDevice* disk);                     // replaces system files, keeps /etc, user profiles, /apps and Program Files

// Copies a directory tree. Used by the installer and the updater.
// skip: optional NULL-terminated list of absolute source paths to leave out.
int  copy_tree(const char* src, const char* dst, const char* const* skip, int* files);
int  mkdir_p(const char* path);
}
