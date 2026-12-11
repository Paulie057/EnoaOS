/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
#ifndef ENOA32_H
#define ENOA32_H
#include <stdint.h>
#if UINTPTR_MAX != UINT32_MAX
#error Native Enoa32 SDK requires an i386 target
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* Native EnoaOS ABI only; not Linux or Win32. */
int32_t enoa32_syscall(uint32_t number,uint32_t a,uint32_t b,uint32_t c);
#ifdef __cplusplus
}
#endif
enum enoa32_flags { ENOA32_READ=1,ENOA32_WRITE=2,ENOA32_CREATE=4,ENOA32_TRUNC=8,ENOA32_APPEND=16 };
static inline int32_t enoa32_write(int fd,const void* buf,uint32_t n){
    return enoa32_syscall(1,(uint32_t)fd,(uintptr_t)buf,n);
}
static inline int32_t enoa32_open(const char* path,uint32_t flags){
    return enoa32_syscall(11,(uintptr_t)path,flags,0);
}
static inline int32_t enoa32_read(int fd,void* buf,uint32_t n){
    return enoa32_syscall(12,(uint32_t)fd,(uintptr_t)buf,n);
}
static inline int32_t enoa32_close(int fd){return enoa32_syscall(13,(uint32_t)fd,0,0);}
static inline int32_t enoa32_getpid(void){return enoa32_syscall(5,0,0,0);}
static inline uintptr_t enoa32_brk(uintptr_t end){return (uint32_t)enoa32_syscall(25,end,0,0);}
static inline int32_t enoa32_getcwd(char* out,uint32_t cap){return enoa32_syscall(30,(uintptr_t)out,cap,0);}
#endif
