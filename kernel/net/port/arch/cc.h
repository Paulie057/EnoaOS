// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
#pragma once
#include <stdint.h>
#include <limits.h>
#undef SSIZE_MAX
#ifdef __cplusplus
extern "C" {
#endif
uint32_t enoa_net_random(void);
void enoa_lwip_assert(const char*);
#ifdef __cplusplus
}
#endif
#define LWIP_RAND() enoa_net_random()
#define LWIP_PLATFORM_DIAG(msg) ((void)0)
#define LWIP_PLATFORM_ASSERT(msg) enoa_lwip_assert(msg)
#define LWIP_NO_UNISTD_H 1
#define LWIP_NO_CTYPE_H 1
#define LWIP_NO_INTTYPES_H 1
#define X8_F "02x"
#define U16_F "u"
#define S16_F "d"
#define X16_F "x"
#define U32_F "u"
#define S32_F "d"
#define X32_F "x"
#define SZT_F "lu"
