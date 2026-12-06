// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
//
// enoa - EnoaSoft hub (part of the "enoasoft" bundle, EnoaSoft edition only).
// Shows the license and the EnoaSoft tool set installed on this machine.
#include "lib/enoa.h"
using namespace enoa;

static void line(const char* name, const char* path, const char* desc) {
    sys::DirEntry e;
    bool present = stat(path, &e) == 0;
    printf("  %-14s %-10s %s\n", name, present ? "[ok]" : "[chybi]", desc);
}

int main() {
    sys::LicenseInfo li;
    license_info(&li);
    print("\n  E N O A S O F T   H U B\n  -----------------------\n");
    printf("  EnoaOS %s", li.edition_name);
    if (li.valid) printf(" - %s, %u mist", li.licensee, li.seats);
    print(li.dev_key ? "  [DEV KEY]\n\n" : "\n\n");
    if (li.edition != 3) {
        print("  Tento hub je soucasti edice EnoaSoft. Aktivuj ji prikazem license.\n\n");
        return 1;
    }
    print("  Nainstalovane nastroje:\n");
    line("enoa", "/apps/enoasoft/enoa", "tento hub");
    line("readme", "/apps/enoasoft/readme.txt", "informace k baliku");
    line("Enoa Engine", "/apps/enoasoft/engine", "nativni port pro EnoaOS se pripravuje");
    line("EnoaCore", "/apps/enoasoft/enoacore", "nativni port pro EnoaOS se pripravuje");
    print("\n  Projekty: /home/<uzivatel>/projekty   Dokumentace: run cat /apps/enoasoft/readme.txt\n\n");
    return 0;
}
