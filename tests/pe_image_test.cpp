// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "../common/pe_image.h"
#include "../common/pe_layout.h"
#include "../common/pe_imports.h"
#include "../common/ewcl_console.h"
#include "../common/ewcl_file.h"
#include "../common/ewcl_vm.h"
#include <cassert>
#include <cstdio>
#include <cstring>

static void put(uint8_t* p,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=uint8_t(v>>(8*i));}
static unsigned fixture(uint8_t* b,bool wide){
    memset(b,0,1024);b[0]='M';b[1]='Z';put(b+60,64,4);
    memcpy(b+64,"PE\0\0",4);auto* c=b+68;
    put(c,wide?0x8664:0x14c,2);put(c+2,1,2);
    unsigned fixed=wide?112:96,optional=fixed+16*8;
    put(c+16,optional,2);put(c+18,2,2);
    auto* h=c+20;
    put(h,wide?0x20b:0x10b,2);put(h+16,0x1000,4);
    put(h+(wide?24:28),wide?0x140000000ULL:0x400000,wide?8:4);
    put(h+32,4096,4);put(h+36,512,4);put(h+56,8192,4);put(h+60,512,4);
    put(h+68,3,2);put(h+fixed-4,16,4);
    auto* s=h+optional;
    memcpy(s,".text",5);put(s+8,64,4);put(s+12,4096,4);
    put(s+16,512,4);put(s+20,512,4);put(s+36,0x60000020,4);
    b[512]=0xc3;return unsigned(s-b);
}
int main(){
    using namespace pe_image;
    for(unsigned mode=0;mode<2;mode++){
        bool wide=mode!=0;uint8_t b[1024];Image img;
        unsigned s=fixture(b,wide);assert(validate(b,sizeof b,img));
        assert(img.abi==(wide?Abi::X86_64:Abi::I386)&&img.entry==4096&&img.count==1&&img.subsystem==3);
        assert(section(b,img,0).raw==512);
        for(unsigned n=0;n<sizeof b;n++)assert(!validate(b,n,img));
        put(b+60,0xffffffff,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+68,wide?0x14c:0x8664,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+70,97,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+84,1,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+86,0x2002,2);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+88+16,0x2000,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+88+32,3000,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+s+12,0xfffff000,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+s+20,0xfffffe00,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(b+s+36,0x40000020,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        unsigned fixed=wide?112:96;auto* d=b+88+fixed;
        put(d,0x1000,4);put(d+4,16,4);assert(validate(b,sizeof b,img));
        put(d+4,0xffffffff,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        put(d+32,0xfffffff8,4);put(d+36,16,4);assert(!validate(b,sizeof b,img));fixture(b,wide);
        // One valid descriptor, then an all-zero terminator.
        fixture(b,wide);d=b+88+(wide?112:96);
        put(d+8,0x1080,4);put(d+12,40,4);
        auto* desc=b+512+0x80;
        put(desc,0x1100,4);put(desc+12,0x1140,4);put(desc+16,0x1120,4);
        memcpy(b+512+0x140,"KERNEL32.dll",13);
        assert(validate(b,sizeof b,img));
        unsigned imports=0;
        assert(import_names(b,sizeof b,img,[&](const char* name){assert(!strcmp(name,"KERNEL32.dll"));++imports;})&&imports==1);
        put(desc+12,0xffffffff,4);
        assert(!import_names(b,sizeof b,img,[](const char*){}));
        put(desc+12,0x1140,4);
        b[512+0x140]='/';
        assert(!import_names(b,sizeof b,img,[](const char*){}));
        b[512+0x140]='K';
        img.imports_size=20;
        assert(!import_names(b,sizeof b,img,[](const char*){}));
        fixture(b,wide);
        put(b+70,2,2);memcpy(b+s+40,b+s,40);assert(!validate(b,sizeof b,img));
    }
    for(unsigned mode=0;mode<2;mode++){
        bool wide=mode!=0;uint8_t b[1024],mapped[8192];
        unsigned sec=fixture(b,wide);
        put(b+sec+8,4096,4); // zero-filled remainder
        auto* d=b+88+(wide?112:96);
        put(d+40,0x1080,4);put(d+44,12,4);
        put(b+640,0x1000,4);put(b+644,12,4);
        put(b+648,((wide?10:3)<<12)|0x100,2);
        uint64_t base=wide?0x140000000ULL:0x400000;
        put(b+768,base+0x1000,wide?8:4);
        pe_layout::Result result;const char* error=nullptr;
        uint64_t target=base+65536;
        unsigned calls=0;
        auto map=[&](uint64_t va,uint32_t flags,const uint8_t* src,unsigned n){
            assert(va>=target&&va-target<sizeof mapped&&n<=4096);
            assert(!(flags&pe_layout::W));++calls;
            memset(mapped+va-target,0,4096);
            if(n)memcpy(mapped+va-target,src,n);
            return true;
        };
        auto patch=[&](uint64_t va,unsigned word,uint64_t value){
            assert(va==target+0x1100&&word==(wide?8:4));
            put(mapped+va-target,value,word);return true;
        };
        assert(pe_layout::build(b,sizeof b,true,map,patch,result,&error));
        assert(result.pages==2&&result.patches==1&&result.entry==target+0x1000);
        assert(pe_image::le(mapped+0x1100,wide?8:4)==target+0x1000);
        assert(mapped[0x1000]==0xc3&&mapped[0x1800]==0);
        assert(!memcmp(mapped,b,512));
        // Wrong relocation type, duplicate target and writable/executable pages
        // must fail before any mapping callback runs.
        calls=0;put(b+648,0x2100,2);
        assert(!pe_layout::build(b,sizeof b,true,map,patch,result,&error)&&!calls);
        put(b+648,((wide?10:3)<<12)|0x100,2);
        put(b+650,((wide?10:3)<<12)|0x100,2);
        assert(!pe_layout::build(b,sizeof b,true,map,patch,result,&error)&&!calls);
        put(b+650,0,2);put(b+sec+36,0xe0000020,4);
        assert(!pe_layout::build(b,sizeof b,true,map,patch,result,&error)&&!calls);
        fixture(b,wide);
        assert(!pe_layout::build(b,sizeof b,true,map,patch,result,&error)&&!calls);
    }
    for(unsigned mode=0;mode<2;mode++){
        bool wide=mode!=0;uint8_t b[1024];fixture(b,wide);
        auto* d=b+88+(wide?112:96);
        put(d+8,0x1080,4);put(d+12,40,4);
        auto* desc=b+640;
        put(desc,0x1100,4);put(desc+12,0x1140,4);put(desc+16,0x1120,4);
        memcpy(b+832,"KERNEL32.dll",13);
        unsigned word=wide?8:4;
        uint64_t ordinal=(uint64_t(1)<<(word*8-1))|17;
        put(b+768,0x1160,word);put(b+768+word,ordinal,word);
        put(b+800,0x1160,word);put(b+800+word,ordinal,word);
        put(b+864,9,2);memcpy(b+866,"ExitProcess",12);
        unsigned count=0,seen=0;const char* error=nullptr;
        auto visitor=[&](const pe_imports::Symbol& s){
            assert(!strcmp(s.dll,"KERNEL32.dll"));
            assert(s.iat_rva==0x1120+seen*word);
            if(!seen)assert(!s.by_ordinal&&s.hint==9&&!strcmp(s.name,"ExitProcess"));
            else assert(s.by_ordinal&&s.ordinal==17);
            ++seen;
        };
        assert(pe_imports::scan(b,sizeof b,visitor,count,&error)&&count==2&&seen==2);
        seen=0;put(b+768+word,ordinal|0x10000,word);
        assert(!pe_imports::scan(b,sizeof b,visitor,count,&error)&&count==0&&seen==0);
        put(b+768+word,ordinal,word);put(b+800+2*word,1,word);
        assert(!pe_imports::scan(b,sizeof b,visitor,count,&error)&&!seen);
        put(b+800+2*word,0,word);put(desc,0,4);put(desc+4,1,4);
        assert(!pe_imports::scan(b,sizeof b,visitor,count,&error)&&!seen);
        put(desc+4,0,4);
        assert(pe_imports::scan(b,sizeof b,visitor,count,&error)&&count==2&&seen==2);
    }
    uint8_t page[4098]{};
    page[0]=page[4097]=0x5a;
    ewcl::make_stubs(page+1);
    assert(page[0]==0x5a&&page[4097]==0x5a);
    for(unsigned i=0;i<ewcl::API_COUNT;i++){
        auto* p=page+1+i*ewcl::SLOT;auto a=ewcl::APIS[i];
        assert(p[0]==0xb8&&pe_image::le(p+1,4)==a.call&&p[5]==0xcd&&p[6]==0x80);
        assert(p[7]==0xc2&&p[8]==a.args*4&&p[9]==0&&ewcl::argc(a.call)==a.args);
    }
    pe_imports::Symbol symbol{};
    strcpy(symbol.dll,"KeRnEl32.DlL");strcpy(symbol.name,"WriteFile");
    assert(ewcl::resolve(symbol)==2);
    symbol.by_ordinal=true;assert(ewcl::resolve(symbol)<0);
    symbol.by_ordinal=false;strcpy(symbol.dll,"user32.dll");assert(ewcl::resolve(symbol)<0);
    strcpy(symbol.dll,"kernel32.dll");strcpy(symbol.name,"writefile");assert(ewcl::resolve(symbol)<0);
    assert(ewcl::argc(0)==99);
    using namespace ewcl_file;
    OpenPlan plan;
    assert(ewcl_file::plan(READ,OpenExisting,plan)&&plan.flags==1);
    assert(ewcl_file::plan(WRITE,CreateNew,plan)&&plan.flags==(2|4|32));
    assert(!ewcl_file::plan(READ,CreateAlways,plan));
    assert(!ewcl_file::plan(0,OpenExisting,plan));
    assert(!ewcl_file::plan(WRITE,99,plan));
    Handles handles;
    auto first=handles.assign(0);
    assert(handles.find(first)==0&&handles.assign(0)==INVALID);
    handles.close(0);auto second=handles.assign(0);
    assert(second!=first&&handles.find(first)<0&&handles.find(second)==0);
    assert(handles.find(1)<0&&handles.find(INVALID)<0);
    char path[256];
    auto translate=[&](const char* str){
        return ewcl_file::path([&](unsigned i,uint32_t& c){if(i>strlen(str))return false;c=(uint8_t)str[i];return true;},path,sizeof path);
    };
    assert(translate("C:\\Users\\ci\\Temp\\file.txt")&&!strcmp(path,"/Users/ci/Temp/file.txt"));
    assert(translate("Temp\\file.txt")&&!strcmp(path,"Temp/file.txt"));
    assert(!translate("C:file.txt")&&!translate("D:\\file.txt"));
    assert(!translate("\\\\server\\file.txt")&&!translate("file:stream"));
    assert(!translate("Temp\\..\\file.txt")&&!translate("file. "));
    assert(!translate("Temp\\")&&!translate("*.txt"));
    assert(!translate("\xc4\x8d.txt"));
    assert(error(-13)==5&&error(-17)==80&&error(-14)==998);
    ewcl_vm::Regions regions;
    bool pages[(ewcl_vm::TOP-ewcl_vm::BASE)/ewcl_vm::PAGE]{};
    auto index=[](uint32_t va){assert(va>=ewcl_vm::BASE&&va<ewcl_vm::TOP);return (va-ewcl_vm::BASE)/ewcl_vm::PAGE;};
    auto available=[&](uint32_t va){return !pages[index(va)];};
    auto map=[&](uint32_t va,uint32_t protect){assert(protect==ewcl_vm::READWRITE);assert(available(va));pages[index(va)]=true;return true;};
    auto unmap=[&](uint32_t va){assert(pages[index(va)]);pages[index(va)]=false;};
    auto a=regions.allocate(4097,ewcl_vm::READWRITE,available,map,unmap);
    auto b=regions.allocate(1,ewcl_vm::READWRITE,available,map,unmap);
    assert(a==ewcl_vm::BASE&&b==a+ewcl_vm::GRANULARITY&&regions.used==12288);
    assert(!regions.release(a+4096,unmap));
    assert(regions.release(a,unmap)&&!regions.release(a,unmap));
    unsigned attempts=0;
    assert(!regions.allocate(8192,ewcl_vm::READWRITE,available,[&](uint32_t va,uint32_t p){return ++attempts==1&&map(va,p);},unmap));
    assert(regions.used==4096&&available(a)&&available(a+4096));
    assert(!regions.allocate(0xffffffffu,ewcl_vm::READWRITE,available,map,unmap));
    assert(!regions.allocate(4096,0x40,available,map,unmap));
    assert(regions.release(b,unmap));
    uint32_t blocks[4]{};
    for(auto& block:blocks){block=regions.allocate(ewcl_vm::MAX_BLOCK,ewcl_vm::READWRITE,available,map,unmap);assert(block);}
    assert(regions.used==ewcl_vm::MAX_BYTES&&!regions.allocate(1,ewcl_vm::READWRITE,available,map,unmap));
    for(auto block:blocks)assert(regions.release(block,unmap));
    assert(!regions.used);
    std::puts("PASS: PE mapping/imports, file APIs and bounded virtual memory allocation/rollback");
}
