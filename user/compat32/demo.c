/* SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available */
/* Copyright (c) 2026 EnoaSoft. All rights reserved. */
#include "enoa32.h"

static const char payload[]="Native Enoa32 file I/O\n";
static const char success[]="ELF32 C: arguments, heap and file I/O OK\n";
static char buffer[sizeof payload]; /* .bss initialization */
static char cwd[256];

int main(const char* args){
    if(!args||args[0]!='o'||args[1]!='k'||args[2])return 61;
    if(enoa32_getpid()<=0)return 62;
    if(enoa32_getcwd(cwd,sizeof cwd)<=0||cwd[0]!='/')return 63;
    uintptr_t base=enoa32_brk(0);
    if(!base||base>0xbfe00000u||enoa32_brk(base+4096)!=base+4096)return 64;
    volatile uint32_t* heap=(volatile uint32_t*)base;
    if(*heap)return 65;
    *heap=0x32334e45u;
    if(*heap!=0x32334e45u||enoa32_brk(base)!=base)return 66;
    for(unsigned i=0;i<sizeof buffer;i++)if(buffer[i])return 67;
    const char* path="Temp/enoa32-test.txt";
    int fd=enoa32_open(path,ENOA32_WRITE|ENOA32_CREATE|ENOA32_TRUNC);
    if(fd<0)return 68;
    if(enoa32_write(fd,payload,sizeof payload-1)!=(int)sizeof payload-1||enoa32_close(fd))return 69;
    fd=enoa32_open(path,ENOA32_READ);
    if(fd<0)return 70;
    if(enoa32_read(fd,buffer,sizeof buffer)!=(int)sizeof payload-1)return 71;
    for(unsigned i=0;i<sizeof payload;i++)if(buffer[i]!=payload[i])return 72;
    if(enoa32_read(fd,buffer,1)!=0||enoa32_close(fd))return 73;
    if(enoa32_open("/system/enoa32-protected.txt",ENOA32_WRITE|ENOA32_CREATE)>=0)return 74;
    if(enoa32_read(99,buffer,1)!=-9)return 75;
    if(enoa32_getcwd((char*)0xc0000000u,256)!=-14)return 76;
    if(enoa32_write(1,success,sizeof success-1)!=(int)sizeof success-1)return 77;
    return 33;
}
