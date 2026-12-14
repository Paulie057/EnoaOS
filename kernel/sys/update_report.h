// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// Optional update result report (docs/UPDATE_API.md, section 2). Off unless the
// administrator ran `update report on`. One anonymous POST per update result:
// version, previous version, channel and installed / rolled_back. Nothing else.
namespace update_report {
bool enabled();
int  set_enabled(bool on);
void installed(const char* version, const char* previous);   // after a confirmed first start
void after_boot();                                            // notices an update that fell back
void send_pending();                                          // background worker, when online
bool pending(char* body, unsigned size);                      // the queued report (for `update report`)
}
