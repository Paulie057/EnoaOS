// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

// EnoaOS product licensing: Ed25519-signed license keys verified offline.
// Format and tooling: tools/enoa-license.py, docs/LICENSING.md.
namespace license {

// Value 2 is retired; keep EnoaSoft at 3 so existing signed keys remain valid.
enum Edition : uint8_t { FREE = 0, PERSONAL = 1, ENOASOFT = 3 };

struct Info {
    Edition  edition;          // effective edition (FREE if no valid license)
    bool     installed;        // a key is stored in /etc/license
    bool     valid;            // signature + format OK and not expired
    char     licensee[32];
    uint16_t seats;
    uint64_t issued;           // unix time
    uint64_t expires;          // 0 = never
    uint64_t id;
    const char* problem;       // why an installed key is not valid

    // online activation (paid editions)
    bool     activated;        // valid activation token for this machine
    uint64_t activated_until;  // token expiry (renewed online in the background)
    uint16_t seats_used;       // as reported by the activation server
    int      grace_days;       // days left to activate online, when not activated
};

void init();                                      // loads /etc/license
const Info& current();

bool parse(const char* text, Info& out);          // verify only, no side effects
int  activate(const char* text, Info* out);       // verify + save; vfs error or -22 if invalid
int  deactivate();
void refresh();                                   // re-evaluate after the activation token changed

const char* edition_name(Edition e);
bool dev_key();                                   // built with the public development key
const uint8_t* signing_key();                     // EnoaSoft Ed25519 public key (licenses + updates)

// edition features
inline bool watermark()       { return current().edition == FREE; }
inline bool custom_wallpaper(){ return current().edition != FREE; }
inline bool commercial_use()  { return current().edition == ENOASOFT; }
inline bool enoasoft_bundle() { return current().edition == ENOASOFT; }
}
