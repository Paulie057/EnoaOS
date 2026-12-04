// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
struct InterruptFrame;

[[noreturn]] void panic(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
[[noreturn]] void panic_exception(InterruptFrame* f);

#define KASSERT(x) do { if (!(x)) panic("assert selhal: %s (%s:%d)", #x, __FILE__, __LINE__); } while (0)
