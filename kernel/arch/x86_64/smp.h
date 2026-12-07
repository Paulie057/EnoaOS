// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once

// Starts the other CPUs listed in the ACPI MADT. Call once the scheduler,
// timer and system calls are up on the bootstrap CPU.
namespace smp {
int start();        // CPUs online afterwards (including the bootstrap CPU)
}
