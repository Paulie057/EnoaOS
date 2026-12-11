// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#pragma once
#include "users.h"
#include "../fs/vfs.h"
#include "../lib/print.h"
#include "../lib/string.h"
#include "../../common/app_layout.h"

namespace studio {
enum class Kind { C, Lua, Web, Empty };
inline const char* entry(Kind kind){
    switch(kind){case Kind::C:return "main.c";case Kind::Lua:return "main.lua";
    case Kind::Web:return "index.html";default:return "README.md";}
}
inline bool parse_kind(const char* name,Kind& kind){
    if(!strcmp(name,"c"))kind=Kind::C;
    else if(!strcmp(name,"lua"))kind=Kind::Lua;
    else if(!strcmp(name,"web"))kind=Kind::Web;
    else if(!strcmp(name,"empty"))kind=Kind::Empty;
    else return false;
    return true;
}
inline bool project_path(const users::User* user,const char* id,char* path){
    if(!user||!strcmp(user->home,"/")||!app_layout::valid_id(id))return false;
    ksnprintf(path,vfs::PATH_MAX,"%s/Projects/%s",user->home,id);
    return true;
}
inline int create(const users::User* user,const char* id,Kind kind,char* path){
    if(!project_path(user,id,path))return vfs::E_INVAL;
    int e=users::ensure_profile(*user);if(e)return e;
    e=vfs::mkdir(path);if(e)return e; // no existing project is modified
    char file[vfs::PATH_MAX];ksnprintf(file,sizeof(file),"%s/%s",path,entry(kind));
    const char* source="";
    switch(kind){
    case Kind::C:source="#include <stdio.h>\n\nint main(void) {\n    puts(\"Hello from Enoa Studio!\");\n    return 0;\n}\n";break;
    case Kind::Lua:source="print(\"Hello from Enoa Studio!\")\n";break;
    case Kind::Web:source="<!doctype html>\n<html lang=\"cs\"><meta charset=\"utf-8\"><title>Enoa Studio</title>\n<h1>Moje stranka</h1>\n<p>EnoaOS developer workspace</p>\n</html>\n";break;
    case Kind::Empty:source="# Enoa Studio project\n";break;
    }
    int err=0;auto* f=vfs::open(file,vfs::O_CREATE|vfs::O_WRITE|vfs::O_EXCL,&err);
    if(!f){vfs::unlink(path);return err?err:vfs::E_IO;}
    auto n=strlen(source);
    if(vfs::write(f,source,n)!=(int64_t)n)e=vfs::E_IO;
    vfs::close(f);
    if(e){vfs::unlink(file);vfs::unlink(path);}
    return e;
}
}
