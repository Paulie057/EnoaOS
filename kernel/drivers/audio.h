// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
namespace audio {
// Experimental Intel ICH AC'97 PCM output. Unsupported devices remain silent.
void init();
bool available();
unsigned hda_count(); // detected PCI HD Audio controllers; no playback support
void probe_hda(bool playback_test=false); // diagnostic; opt-in emulated-codec PCM test
bool busy();
const char* status();
bool play_async(const char* path);
void stop();
}
