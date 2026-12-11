// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

namespace app_layout {
inline constexpr const char* NATIVE="/Program Files";
inline constexpr const char* X86="/Program Files (x86)";
inline constexpr const char* DATA="/ProgramData";
inline constexpr const char* LEGACY="/apps";

// Canonical package IDs are deliberately lowercase and cannot contain path
// separators, spaces, dot segments or FAT aliases.
inline bool valid_id(const char* name){
    unsigned n=0;
    for(;name[n];++n){
        char c=name[n];
        if(n>=24||!((c>='a'&&c<='z')||(c>='0'&&c<='9')||(n&&c=='-')||(n&&c=='_')))return false;
    }
    return n!=0;
}
}
