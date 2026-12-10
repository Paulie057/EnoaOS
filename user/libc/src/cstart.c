/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
/* main() for C programs built with clang and libenoa's crt0: their own main
   is compiled as __enoa_c_main (-Dmain=__enoa_c_main). */
int __enoa_libc_start(int (*entry)(int, char**));
int __enoa_c_main(int argc, char** argv);
int main(void) { return __enoa_libc_start(__enoa_c_main); }
