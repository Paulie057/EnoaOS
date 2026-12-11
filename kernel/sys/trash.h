// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "../fs/vfs.h"
#include "../lib/string.h"
#include "fs_policy.h"

namespace trash {
constexpr int N=vfs::PATH_MAX;
inline char lower(char c){return c>='A'&&c<='Z'?char(c+32):c;}
inline bool within(const char* root,const char* path){
    unsigned i=0;
    for(;root[i];i++)if(!path[i]||lower(root[i])!=lower(path[i]))return false;
    return path[i]=='/';
}
inline bool equal(const char* a,const char* b){
    while(*a&&*b&&lower(*a)==lower(*b)){++a;++b;}
    return !*a&&!*b;
}
inline bool join(const char* base,const char* name,char* out){
    return vfs::normalize(base,name,out,N);
}
inline bool has(const char* s,char c){for(;*s;s++)if(*s==c)return true;return false;}
inline bool leaf(const char* name){
    return *name&&strcmp(name,".")&&strcmp(name,"..")&&!has(name,'/')&&!has(name,'\\');
}
inline const char* basename(const char* path){
    const char* b=path;for(;*path;path++)if(*path=='/')b=path+1;return b;
}
inline bool allowed(const char* home,const char* path){
    char root[N],bin[N],meta[N];
    if(!home||equal(home,"/")||!join(home,"Trash",bin)||!join(home,"AppData",meta)||
       !vfs::normalize("/",path,root,N)||strcmp(root,path)||!within(home,path))return false;
    if(equal(bin,path)||within(bin,path)||equal(meta,path)||within(meta,path))return false;
    // Do not move standard profile directories themselves.
    const char* tail=path+strlen(home)+1;
    if(!has(tail,'/')){
        const char* reserved[]={"Desktop","Documents","Downloads","Projects","Pictures","Music","Videos","Temp"};
        for(auto name:reserved)if(equal(tail,name))return false;
    }
    return true;
}
inline int copy_verified(const char* src,const char* dst){
    vfs::Inode before,after;
    if(!vfs::lookup(src,before)||before.dir)return vfs::E_INVAL;
    int e=0;auto* in=vfs::open(src);
    if(!in)return vfs::E_IO;
    auto* out=vfs::open(dst,vfs::O_WRITE|vfs::O_CREATE|vfs::O_EXCL,&e);
    if(!out){vfs::close(in);return e?e:vfs::E_IO;}
    char buf[1024];uint64_t total=0;int64_t n;
    while((n=vfs::read(in,buf,sizeof(buf)))>0){
        if(vfs::write(out,buf,n)!=n){e=vfs::E_IO;break;}
        total+=n;
    }
    if(n<0||total!=before.size)e=vfs::E_IO;
    vfs::close(out);vfs::close(in);
    if(!e&&(!vfs::lookup(src,after)||after.size!=before.size||after.mtime!=before.mtime))e=vfs::E_IO;
    if(!e){
        auto* a=vfs::open(src);auto* b=vfs::open(dst);
        char check[1024];uint64_t verified=0;
        if(!a||!b)e=vfs::E_IO;
        else while(!e){
            n=vfs::read(a,buf,sizeof(buf));int64_t m=vfs::read(b,check,sizeof(check));
            if(n<0||m!=n){e=vfs::E_IO;break;}
            if(!n)break;
            if(memcmp(buf,check,n)){e=vfs::E_IO;break;}verified+=n;
        }
        if(a)vfs::close(a);if(b)vfs::close(b);
        if(verified!=before.size)e=vfs::E_IO;
    }
    if(e)vfs::unlink(dst); // only our exclusively created destination
    return e;
}
inline bool entry_paths(const char* home,const char* name,char* entry,char* data,char* origin){
    char bin[N];
    return home&&!equal(home,"/")&&leaf(name)&&join(home,"Trash",bin)&&join(bin,name,entry)&&
           join(entry,"data",data)&&join(entry,"origin",origin);
}
inline int put(const char* home,const char* path){
    if(!allowed(home,path)||fs_policy::check(path,fs_policy::REMOVE))return vfs::E_ACCES;
    vfs::Inode node;if(!vfs::lookup(path,node))return vfs::E_NOENT;
    // No atomic rename in current VFS. Never emulate moving a nonempty tree.
    if(node.dir)return vfs::E_ISDIR;
    char entry[N],data[N],origin[N];
    if(!entry_paths(home,basename(path),entry,data,origin))return vfs::E_INVAL;
    int e=vfs::mkdir(entry);if(e)return e; // collision refuses, never overwrites
    e=copy_verified(path,data);
    if(!e)e=vfs::write_all(origin,path,strlen(path));
    if(e){vfs::unlink(data);vfs::unlink(origin);vfs::unlink(entry);return e;}
    e=vfs::unlink(path);
    // If source removal fails retain both copies rather than risking data loss.
    return e;
}
inline int origin_path(const char* home,const char* origin,char* path){
    auto* f=vfs::open(origin);if(!f)return vfs::E_NOENT;
    int64_t n=vfs::read(f,path,N);vfs::close(f);
    if(n<=0||n>=N)return vfs::E_INVAL;
    path[n]=0;
    if(strlen(path)!=unsigned(n)||!allowed(home,path))return vfs::E_ACCES;
    return 0;
}
inline int purge(const char* home,const char* name){
    char entry[N],data[N],origin[N];vfs::Inode node;
    if(!entry_paths(home,name,entry,data,origin))return vfs::E_INVAL;
    if(!vfs::lookup(data,node)||node.dir)return vfs::E_INVAL;
    int e=vfs::unlink(data);
    if(!e)e=vfs::unlink(origin);
    if(!e)e=vfs::unlink(entry);
    return e;
}
inline int restore(const char* home,const char* name){
    char entry[N],data[N],origin[N],dst[N];
    if(!entry_paths(home,name,entry,data,origin))return vfs::E_INVAL;
    int e=origin_path(home,origin,dst);
    if(e)return e;
    if(!equal(basename(dst),name))return vfs::E_INVAL;
    e=copy_verified(data,dst); // O_EXCL refuses overwriting
    if(e)return e;
    return purge(home,name);
}
}
