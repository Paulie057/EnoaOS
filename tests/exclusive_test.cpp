// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../kernel/fs/vfs.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <cstdio>
void* kmalloc(size_t n){return std::malloc(n);}void kfree(void* p){std::free(p);}
// The VFS asks fs_policy before changing files; this test exercises other
// rules, so every change is allowed here.
#include "../kernel/sys/fs_policy.h"
namespace fs_policy { int check(const char*, Op) { return 0; } }
// vfs.cpp formats alias paths with ksnprintf; the host's vsnprintf does it here
#include <cstdarg>
#include <cstdio>
int ksnprintf(char* buf, size_t size, const char* fmt, ...) { va_list ap; va_start(ap, fmt); int n = std::vsnprintf(buf, size, fmt, ap); va_end(ap); return n; }
namespace sched { void sleep_ms(uint64_t) {} }   // unmount waits for busy mounts; none here
struct Fake: vfs::FileSystem {
 bool exists=true;unsigned creates=0,writes=0;const char* type()const override{return "test";}
 vfs::Inode root()override{vfs::Inode n{};n.fs=this;n.dir=true;return n;}
 bool writable()override{return true;}
 bool find(const vfs::Inode&,const char* name,vfs::Inode& n)override{if(!exists||strcmp(name,"file"))return false;n={};n.fs=this;n.size=4;return true;}
 bool list(const vfs::Inode&,vfs::ListFn,void*)override{return true;}
 int64_t read(const vfs::Inode&,uint64_t,void*,uint64_t)override{return 0;}
 int create(const vfs::Inode&,const char*,bool,vfs::Inode& n)override{creates++;exists=true;n={};n.fs=this;return 0;}
 int64_t write(vfs::Inode&,uint64_t,const void*,uint64_t n)override{writes++;return n;}
};
int main(){Fake fs;assert(vfs::mount_root(&fs,"test"));int error=0;
 assert(!vfs::open("/file",vfs::O_CREATE|vfs::O_WRITE|vfs::O_EXCL,&error));assert(error==vfs::E_EXIST);assert(!fs.creates&&!fs.writes);
 fs.exists=false;auto* f=vfs::open("/file",vfs::O_CREATE|vfs::O_WRITE|vfs::O_EXCL,&error);assert(f&&fs.creates==1);vfs::close(f);
 assert(!vfs::open("/file",vfs::O_CREATE|vfs::O_WRITE|vfs::O_EXCL,&error));assert(fs.creates==1&&!fs.writes);
 puts("PASS: exclusive creation preserves an existing destination");}
