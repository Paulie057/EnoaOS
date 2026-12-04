#pragma once
#include "../common/bootinfo.h"

namespace shell {
[[noreturn]] void run(const enoa::BootInfo* bi);
}
