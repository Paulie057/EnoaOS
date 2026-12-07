// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include <stdint.h>

namespace net {
// ICMP echo to an IPv4 address (network order). Returns the round trip in
// microseconds, -1 when no reply came in time, -2 when the network is down.
int64_t ping(const uint8_t ip[4], uint16_t seq, uint32_t timeout_ms, uint8_t* ttl = nullptr);
}
