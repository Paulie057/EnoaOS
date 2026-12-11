/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* TinyCC configuration for EnoaOS (built with clang against user/libc). */
#define TCC_VERSION "0.9.28-enoaos"
#define TCC_TARGET_X86_64 1
#define CONFIG_TCC_STATIC 1          /* no dlopen in tcc itself */
#define CONFIG_TCC_BACKTRACE 0
#define CONFIG_TCC_BCHECK 0
#define CONFIG_TCC_SEMLOCK 0
#define CONFIG_TCC_PREDEFS 1         /* tccdefs.h compiled in (tccdefs_.h) */
#define CONFIG_TCCDIR "/lib/tcc"
#define CONFIG_TCC_SYSINCLUDEPATHS "{B}/include"
#define CONFIG_TCC_LIBPATHS "{B}/lib"
#define CONFIG_TCC_CRTPREFIX "{B}/lib"
#define CONFIG_TCC_ELFINTERP "-"
#define CONFIG_TCC_SWITCHES "-static" /* tcc_new consumes this in the pinned upstream */
#define GCC_MAJOR 0
#define CC_NAME CC_clang
