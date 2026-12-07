// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stddef.h>
#include <stdint.h>

// USB 3 host controller (xHCI): hubs, USB keyboards and mice (HID boot
// protocol) and USB drives (block devices usbN, FAT32 mounted under /media).
// Polled by the "usbd" thread; hot-plug everywhere.
namespace xhci {

int  init();                      // controllers found; starts usbd when > 0

struct DeviceInfo {
    uint8_t  controller, port, speed, slot;
    uint16_t vendor, product;
    uint8_t  cls, subclass, protocol;   // of the interface in use (HID)
    const char* role;                    // "klavesnice", "mys", "hub", "disk", "nepodporovano"
    uint32_t reports;                    // input reports received
    uint32_t route;                      // hub route string (0 on a root port)
    uint8_t  depth;                      // hubs between the root port and the device
    char     detail[16];
};
int  devices(DeviceInfo* out, int max);
int  controllers();
void path(const DeviceInfo& d, char* out, size_t size);   // "5" or "5.3.2"
const char* speed_name(uint8_t speed);
}
