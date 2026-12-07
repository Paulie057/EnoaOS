// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// USB 3 host controller (xHCI) with USB keyboards and mice (HID boot
// protocol). Polled by the "usbd" thread; hot-plug is supported on root ports.
namespace xhci {

int  init();                      // controllers found; starts usbd when > 0

struct DeviceInfo {
    uint8_t  controller, port, speed, slot;
    uint16_t vendor, product;
    uint8_t  cls, subclass, protocol;   // of the interface in use (HID)
    const char* role;                    // "klavesnice", "mys", "hub", "nepodporovano"
    uint32_t reports;                    // input reports received
};
int  devices(DeviceInfo* out, int max);
int  controllers();
const char* speed_name(uint8_t speed);
}
