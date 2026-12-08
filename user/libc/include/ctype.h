/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* EnoaOS libc: character classes (ASCII; bytes >= 128 are none of these) */
#ifndef _ENOA_CTYPE_H
#define _ENOA_CTYPE_H
#ifdef __cplusplus
extern "C" {
#endif
int isalnum(int c); int isalpha(int c); int isblank(int c); int iscntrl(int c); int isdigit(int c);
int isgraph(int c); int islower(int c); int isprint(int c); int ispunct(int c); int isspace(int c);
int isupper(int c); int isxdigit(int c); int tolower(int c); int toupper(int c);
#ifdef __cplusplus
}
#endif
#endif
