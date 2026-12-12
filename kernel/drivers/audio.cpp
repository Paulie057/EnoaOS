// SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
// Copyright (c) 2026 EnoaSoft. All rights reserved.
#include "audio.h"
#include "pci.h"
#include "../arch/x86_64/cpu.h"
#include "../fs/vfs.h"
#include "../mm/pmm.h"
#include "../mm/vmm.h"
#include "../mm/heap.h"
#include "../lib/string.h"
#include "../lib/print.h"
#include "../sched/sched.h"
#include "../sched/timer.h"
#include "../../common/wav_pcm.h"
#include "../../common/hda_probe.h"
#include "../../common/hda_topology.h"
#include "../../common/hda_stream.h"
#include "../lib/mutex.h"

namespace {
// Intel ICH AC'97 (8086:2415): native mixer and PCM-out bus master.
// Polling is confined to a worker thread; all waits have a deadline.
// Reference: Intel ICH AC'97 programmer's reference, PCM-out register set.
uint16_t mixer=0,bm=0;
bool ready=false,running=false,cancelled=false;
const char* state="AC97 nenalezen";
char request[vfs::PATH_MAX]{};
constexpr unsigned PO=0x10, SR=PO+6, CR=PO+11;
struct Descriptor {uint32_t address;uint16_t samples,flags;};
static_assert(sizeof(Descriptor)==8);
bool wait_status(unsigned mask,unsigned wanted,unsigned timeout){
    auto start=timer::uptime_ms();
    do{
        if((cpu::inw(bm+SR)&mask)==wanted)return true;
        sched::sleep_ms(10);
    }while(timer::uptime_ms()-start<timeout);
    return false;
}
bool reset_channel(){
    cpu::outb(bm+CR,0);
    if(!wait_status(1,1,100))return false;
    cpu::outb(bm+CR,2);
    auto start=timer::uptime_ms();
    do{
        if(!(cpu::inb(bm+CR)&2)){cpu::outw(bm+SR,0x1c);return true;}
        sched::sleep_ms(10);
    }while(timer::uptime_ms()-start<100);
    return false;
}
void worker(void*){
    vfs::Inode node;uint8_t* file=nullptr;uint64_t size=0;
    wav::Pcm pcm;
    if(cancelled){state="zastaveno";running=false;return;}
    if(!vfs::lookup(request,node)||node.dir||node.size>wav::MAX_FILE||
       !vfs::read_all(request,&file,&size)||!wav::parse(file,size,pcm)){
        if(file)kfree(file);
        state="neplatny WAV";running=false;return;
    }
    unsigned bytes=wav::frames(pcm)*4u,pages=(bytes+4095)/4096;
    auto data=pmm::alloc_pages(pages),list=pmm::alloc_page();
    if(!data||!list||data+uint64_t(pages)*4096>0x100000000ULL||list>=0x100000000ULL){
        if(data)pmm::free_pages(data,pages);
        if(list)pmm::free_page(list);
        kfree(file);state="DMA pamet nedostupna";running=false;return;
    }
    auto* out=(uint8_t*)pmm::phys_to_virt(data);
    auto* descriptors=(Descriptor*)pmm::phys_to_virt(list);
    wav::stereo(pcm,out);kfree(file);
    unsigned count=0;
    for(unsigned off=0;off<bytes;){
        unsigned n=bytes-off;if(n>65536)n=65536;
        descriptors[count++]={uint32_t(data+off),uint16_t(n/2),0};off+=n;
    }
    // Eight seconds at 48k stereo needs at most 24 of the 32 descriptors.
    if(!reset_channel()||cancelled){
        pmm::free_pages(data,pages);pmm::free_page(list);
        state="start zvuku odmitnut";running=false;return;
    }
    asm volatile("mfence" ::: "memory");
    cpu::outl(bm+PO,uint32_t(list));cpu::outb(bm+PO+5,count-1);
    cpu::outb(bm+CR,1);
    auto start=timer::uptime_ms();
    unsigned duration=bytes/192+1500;
    bool complete=false;
    do{
        unsigned sr=cpu::inw(bm+SR);
        if(sr&0x10)break;
        if((sr&3)==3){complete=true;break;}
        if(cancelled)break;
        sched::sleep_ms(10);
    }while(timer::uptime_ms()-start<duration);
    bool stopped=reset_channel();
    if(stopped){
        pmm::free_pages(data,pages);pmm::free_page(list);
    }else{
        // Never free a DMA buffer unless the engine is confirmed stopped.
        // Disable further playback; retain this bounded allocation until reboot.
        ready=false;
    }
    state=stopped?(cancelled?"zastaveno":complete?"prehrano":"chyba prehravani"):"DMA zastaveni selhalo";
    running=false;
    kprintf("\n  Audio AC97: %s\n",state);
}
}
namespace audio {
void init(){
    for(int i=0;i<pci::count();i++){
        auto& d=pci::get(i);
        if(d.vendor!=0x8086||d.device!=0x2415||d.class_code!=4||d.subclass!=1)continue;
        uint32_t a=pci::read32(d,0x10),b=pci::read32(d,0x14);
        if(!(a&1)||!(b&1)||(a&~3u)>0xff00||(b&~3u)>0xff00||!(a&~3u)||!(b&~3u))continue;
        mixer=a&~3u;bm=b&~3u;
        pci::write16(d,4,pci::read16(d,4)|5);
        cpu::outl(bm+0x2c,2); // AC-link cold reset deasserted, IRQs disabled
        auto start=timer::uptime_ms();
        while(!(cpu::inl(bm+0x30)&0x100)&&timer::uptime_ms()-start<250)sched::sleep_ms(10);
        if(!(cpu::inl(bm+0x30)&0x100)){state="AC97 codec nedostupny";return;}
        cpu::outw(mixer+0x00,0);
        cpu::outw(mixer+0x26,0);
        cpu::outw(mixer+0x02,0x0808); // conservative master volume
        cpu::outw(mixer+0x18,0x0808);
        ready=reset_channel();state=ready?"pripraveno":"AC97 reset selhal";return;
    }
}
namespace {
Mutex hda_probe_lock;
struct HdaIo{
    volatile uint8_t* r;
    uint16_t status(){return *(volatile uint16_t*)(r+0x68);}
    void set_status(uint16_t v){*(volatile uint16_t*)(r+0x68)=v;}
    void command(uint32_t v){*(volatile uint32_t*)(r+0x60)=v;}
    uint32_t response(){return *(volatile uint32_t*)(r+0x64);}
    bool idle(){return !((*(volatile uint8_t*)(r+0x4c)|*(volatile uint8_t*)(r+0x5c))&2);}
    void wait(){sched::sleep_ms(1);}
};
struct HdaTestRoute {
    uint8_t codec=0,pin=0,converter=0,input=0;
    bool valid=false;
};
void discover_codecs(volatile uint8_t* r,unsigned mask,HdaTestRoute* test=nullptr){
    HdaIo io{r};
    unsigned budget=hda_probe::MAX_QUERIES;
    auto read=[&](unsigned codec,unsigned node,unsigned id,uint32_t& value,hda_probe::Query query=hda_probe::Query::Parameter){
        if(!budget){kprintf("  HDA: discovery budget exhausted\n");return false;}
        --budget;
        auto status=hda_probe::read(io,uint8_t(codec),uint8_t(node),uint8_t(id),value,query);
        if(status!=hda_probe::Result::Ok){
            kprintf("  HDA: codec %u query stopped (status=%u)\n",codec,unsigned(status));return false;
        }
        return true;
    };
    for(unsigned codec=0;codec<15;codec++){
        if(!(mask&(1u<<codec)))continue;
        uint32_t id=0,revision=0,children=0;
        if(!read(codec,0,0,id)||!read(codec,0,2,revision)||!read(codec,0,4,children))return;
        if(!id||id==0xffffffffu){kprintf("  HDA: invalid codec identity\n");continue;}
        kprintf("  HDA codec %u: vendor=%04x device=%04x revision=%08x\n",codec,id>>16,id&0xffff,revision);
        hda_probe::Nodes groups;
        if(!hda_probe::nodes(children,groups)){kprintf("  HDA: invalid function group range\n");continue;}
        for(unsigned n=groups.first;n<groups.first+groups.count;n++){
            uint32_t type=0;
            if(!read(codec,n,5,type))return;
            if((type&255)!=1)continue;
            uint32_t subtree=0;
            if(!read(codec,n,4,subtree))return;
            hda_probe::Nodes widgets;
            if(!hda_probe::nodes(subtree,widgets)){kprintf("  HDA: invalid widget range\n");continue;}
            unsigned outputs=0,inputs=0,pins=0;
            uint32_t widget_caps[128]{};
            for(unsigned w=widgets.first;w<widgets.first+widgets.count;w++){
                uint32_t caps=0;
                if(!read(codec,w,9,caps))return;
                widget_caps[w]=caps;
                if(caps==0xffffffffu){kprintf("  HDA: invalid widget capabilities\n");return;}
                unsigned kind=(caps>>20)&15;
                if(kind==0)++outputs;
                else if(kind==1)++inputs;
                else if(kind==4)++pins;
            }
            kprintf("  HDA audio group %u:%u: widgets=%u output=%u input=%u pins=%u\n",
                codec,n,widgets.count,outputs,inputs,pins);
            unsigned analog_pins=0,pcm_converters=0;
            hda_topology::Graph graph;
            uint32_t group_rates=0,group_formats=0;
            bool group_read=false;
            for(unsigned w=widgets.first;w<widgets.first+widgets.count;w++){
                uint32_t caps=widget_caps[w];
                unsigned kind=(caps>>20)&15;
                if(kind==0){
                    uint32_t rates=0,formats=0;
                    if(caps&(1u<<4)){ // converter overrides function group formats
                        if(!read(codec,w,0x0a,rates)||!read(codec,w,0x0b,formats))return;
                    }else{
                        if(!group_read){
                            if(!read(codec,n,0x0a,group_rates)||!read(codec,n,0x0b,group_formats))return;
                            group_read=true;
                        }
                        rates=group_rates;formats=group_formats;
                    }
                    bool pcm=hda_probe::pcm48_stereo16(caps,rates,formats);
                    if(pcm){++pcm_converters;graph.kind[w]=hda_topology::Kind::Converter;}
                    kprintf("  HDA converter %u:%u: rates=%08x formats=%08x analog_pcm48_s16=%u\n",
                        codec,w,rates,formats,unsigned(pcm));
                }else if(kind==4){
                    uint32_t pc=0,config=0;
                    if(!read(codec,w,0x0c,pc)||!read(codec,w,0,config,hda_probe::Query::PinDefault))return;
                    if(pc==0xffffffffu||config==0xffffffffu){
                        kprintf("  HDA: invalid pin capabilities/configuration\n");return;
                    }
                    auto pin=hda_probe::pin(pc,config);
                    bool candidate=!(caps&(1u<<9))&&pin.analog_output_candidate();
                    if(candidate){++analog_pins;graph.kind[w]=hda_topology::Kind::Pin;}
                    kprintf("  HDA pin %u:%u: device=%u connectivity=%u location=%u association=%u sequence=%u output=%u input=%u headphone=%u digital_display=%u analog_candidate=%u\n",
                        codec,w,pin.device,pin.connectivity,pin.location,pin.association,pin.sequence,
                        unsigned(pin.output),unsigned(pin.input),unsigned(pin.headphone),
                        unsigned(pin.digital_display),unsigned(candidate));
                }
                if(!(caps&(1u<<9))){
                    if(kind==2)graph.kind[w]=hda_topology::Kind::Mixer;
                    if(kind==3)graph.kind[w]=hda_topology::Kind::Selector;
                }
            }
            kprintf("  HDA output inventory %u:%u: analog_pins=%u pcm48_s16_converters=%u (routing not verified)\n",
                codec,n,analog_pins,pcm_converters);
            // Connection lists point from each sink widget toward its sources.
            // No selector, amplifier, power or stream registers are changed.
            bool valid_graph=true;
            for(unsigned w=widgets.first;w<widgets.first+widgets.count;w++){
                auto kind=graph.kind[w];
                if(kind!=hda_topology::Kind::Pin&&kind!=hda_topology::Kind::Mixer&&kind!=hda_topology::Kind::Selector)continue;
                if(!(widget_caps[w]&(1u<<8)))continue;
                uint32_t length=0;
                if(!read(codec,w,0x0e,length))return;
                hda_topology::Connections links;
                bool ok=hda_topology::decode(length,widgets.first,widgets.first+widgets.count,
                    [&](unsigned index,uint32_t& word){
                        return read(codec,w,index,word,hda_probe::Query::ConnectionList);
                    },links);
                if(!ok){
                    kprintf("  HDA: invalid/incomplete connection list %u:%u\n",codec,w);
                    valid_graph=false;break;
                }
                graph.connect(w,links);
            }
            unsigned routes=0;
            if(valid_graph){
                for(unsigned w=widgets.first;w<widgets.first+widgets.count;w++){
                    hda_topology::Route route;
                    if(graph.plan(w,route)){
                        ++routes;
                        // First runtime test deliberately limited to known emulated codecs
                        // and direct analog paths. Real codecs need power/amp/EAPD policy.
                        if(test&&!test->valid&&route.count==2&&
                           ((id>>16)==0x1af4&&((id&0xffffu)>>4)>=1&&
                            ((id&0xffffu)>>4)<=3&&(id&15)<=2)){
                            *test={uint8_t(codec),route.node[0],route.node[1],route.input_index[0],true};
                        }
                        kprintf("  HDA route candidate %u:%u <- converter %u hops=%u\n",
                            codec,w,unsigned(route.node[route.count-1]),route.count-1);
                        for(unsigned hop=0;hop+1<route.count;hop++)
                            kprintf("    HDA route step: nid=%u input=%u source=%u\n",
                                unsigned(route.node[hop]),unsigned(route.input_index[hop]),
                                unsigned(route.node[hop+1]));
                    }
                }
            }
            kprintf("  HDA topology %u:%u: analog_routes=%u complete=%u (no playback)\n",
                codec,n,routes,unsigned(valid_graph));
        }
    }
}
struct HdaStreamIo {
    volatile uint8_t* p;
    uint8_t r8(unsigned off){return p[off];}
    uint16_t r16(unsigned off){return *(volatile uint16_t*)(p+off);}
    uint32_t r32(unsigned off){return *(volatile uint32_t*)(p+off);}
    void w8(unsigned off,uint8_t v){p[off]=v;}
    void w16(unsigned off,uint16_t v){*(volatile uint16_t*)(p+off)=v;}
    void w32(unsigned off,uint32_t v){*(volatile uint32_t*)(p+off)=v;}
    void wait(){sched::sleep_ms(10);}
    void fence(){asm volatile("mfence" ::: "memory");}
};
// Explicit, short, low-amplitude test; never called at boot or for an
// unrecognized codec. Completion means the final BDL was fetched, not that
// the last sample reached a speaker. On failed stop, retain the DMA pages.
void run_hda_test(const pci::Device& d,volatile uint8_t* r,unsigned caps,
                  const HdaTestRoute& route,bool& fenced){
    if(!route.valid||!((caps>>12)&15)){
        kprintf("  HDA test: no supported emulated direct output\n");return;
    }
    HdaIo codec{r};
    auto verb=[&](uint8_t nid,uint32_t payload){
        uint32_t answer=0;
        uint32_t word=(uint32_t(route.codec)<<28)|(uint32_t(nid)<<20)|payload;
        return hda_probe::execute(codec,route.codec,word,answer)==hda_probe::Result::Ok;
    };
    constexpr unsigned frames=24000,bytes=frames*4;
    hda_dma::Layout l;
    if(!hda_dma::layout(bytes,l))return;
    unsigned pages=(l.cyclic_bytes+4095)/4096;
    auto data=pmm::alloc_pages(pages),list=pmm::alloc_page();
    if(!data||!list){
        if(data)pmm::free_pages(data,pages);
        if(list)pmm::free_page(list);
        kprintf("  HDA test: DMA allocation failed\n");return;
    }
    auto* pcm=(int16_t*)pmm::phys_to_virt(data);
    auto* bdl=(hda_dma::Descriptor*)pmm::phys_to_virt(list);
    bool dma64=caps&1;
    if(!hda_dma::build(bytes,data,pages*4096,list,dma64,bdl,hda_dma::MAX_BDL,l)){
        pmm::free_pages(data,pages);pmm::free_page(list);
        kprintf("  HDA test: DMA address/layout rejected\n");return;
    }
    // A soft 400 Hz triangle tone followed by 100 ms of silence.
    // Zeroed allocation also supplies BDL alignment padding.
    for(unsigned i=0;i<19200;i++){
        unsigned phase=i%120;
        int sample=(phase<60?int(phase):120-int(phase))*16-480;
        pcm[i*2]=pcm[i*2+1]=int16_t(sample);
    }
    bdl[l.entries-1].flags=1; // completion status on final entry only
    unsigned index=(caps>>8)&15; // first dedicated output stream, after input streams
    HdaStreamIo stream{r+0x80+0x20*index};
    bool prepared=hda_stream::prepare(stream,l,list,dma64,1);
    // Reset cleared stream tag; only configure the selected codec.
    bool configured=prepared&&verb(route.pin,0x70100u|route.input)&&
        verb(route.pin,0x70740u)&&verb(route.converter,0x20000u|hda_dma::FORMAT)&&
        verb(route.converter,0x70610u);
    bool fetched=false,enabled=false;
    if(configured){
        uint16_t cmd=pci::read16(d,4);
        pci::write16(d,4,cmd|4);
        enabled=bool(pci::read16(d,4)&4);
        if(enabled&&hda_stream::start(stream))
            fetched=hda_stream::completion(stream,200)==hda_stream::Completion::Fetched;
    }
    bool stopped=hda_stream::stop(stream);
    // Disable PCI DMA even if stream stop failed. Never recycle uncertain pages.
    pci::write16(d,4,pci::read16(d,4)&~4u);
    bool dma_off=!(pci::read16(d,4)&4);
    if(stopped&&dma_off){
        pmm::free_pages(data,pages);pmm::free_page(list);
    }else{
        fenced=true;
        kprintf("  HDA test: DMA stop unconfirmed, controller fenced and pages retained\n");
    }
    if(fetched&&stopped&&dma_off)
        kprintf("  HDA test: PCM DMA complete, stopped and pages released\n");
    else
        kprintf("  HDA test: failed prepare=%u codec=%u master=%u fetched=%u stop=%u\n",
            unsigned(prepared),unsigned(configured),unsigned(enabled),unsigned(fetched),unsigned(stopped&&dma_off));
}
}
unsigned hda_count(){
    unsigned n=0;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        if(d.class_code==4&&d.subclass==3)++n;
    }
    return n;
}
// Explicit controller/link probe. No stream or bus-master DMA is enabled.
// Intel HDA 1.0a: GCAP 0x00, GCTL.CRST 0x08, STATESTS 0x0e.
// Firmware may leave PCI bus mastering enabled with every DMA engine idle.
// Refuse active engines; keep bus mastering disabled throughout the probe.
void probe_hda(bool playback_test){
    MutexGuard guard(hda_probe_lock);
    static bool fenced[256]{};
    unsigned found=0;
    for(int i=0;i<pci::count();i++){
        const auto& d=pci::get(i);
        if(d.class_code!=4||d.subclass!=3)continue;
        ++found;
        if(i>=256||fenced[i]){kprintf("  HDA: controller fenced, reboot required\n");continue;}
        uint32_t lo=pci::read32(d,0x10);
        uint16_t cmd=pci::read16(d,4);
        uint64_t bar=pci::bar_address(d,0);
        if((d.header_type&0x7f)!=0||(lo&1)||((lo>>1)&3)==1||((lo>>1)&3)==3||
           !bar||(bar&0xfff)||bar>= (1ULL<<52)){
            kprintf("  HDA %04x:%04x: invalid BAR (raw=%x, command=%x)\n",d.vendor,d.device,lo,unsigned(cmd));
            continue;
        }
        // Cache one mapping per PCI function for repeated diagnostic commands.
        static volatile uint8_t* mapped[256]{};
        if(i>=256)continue;
        if(!mapped[i])mapped[i]=(volatile uint8_t*)vmm::map_mmio(bar,4096);
        auto* r=mapped[i];
        auto& gctl=*(volatile uint32_t*)(r+8);
        auto& gcap=*(volatile uint16_t*)(r);
        auto& statests=*(volatile uint16_t*)(r+0x0e);
        pci::write16(d,4,cmd|2); // allow inspection without altering existing DMA state
        if(gcap==0xffff||gctl==0xffffffffu){
            pci::write16(d,4,cmd);
            kprintf("  HDA %04x:%04x: registers inaccessible\n",d.vendor,d.device);
            continue;
        }
        // GCAP: OSS[15:12], ISS[11:8], BSS[7:3].
        // Each stream descriptor occupies 0x20 bytes starting at 0x80.
        unsigned caps=gcap;
        unsigned streams=((caps>>12)&15)+((caps>>8)&15)+((caps>>3)&31);
        bool active=(*(volatile uint8_t*)(r+0x4c)&2)||
                    (*(volatile uint8_t*)(r+0x5c)&2)||
                    (*(volatile uint16_t*)(r+0x68)&1);
        for(unsigned j=0;j<streams;j++)
            if(*(volatile uint8_t*)(r+0x80+0x20*j)&2)active=true;
        if(active){
            pci::write16(d,4,cmd);
            kprintf("  HDA %04x:%04x: active DMA, probe refused\n",d.vendor,d.device);
            continue;
        }
        pci::write16(d,4,(cmd|2)&~4u);
        if(pci::read16(d,4)&4){
            pci::write16(d,4,cmd);
            kprintf("  HDA %04x:%04x: cannot disable bus mastering\n",d.vendor,d.device);
            continue;
        }
        auto wait_reset=[&](bool up){
            auto start=timer::uptime_ms();
            do{
                if(bool(gctl&1)==up)return true;
                sched::sleep_ms(10);
            }while(timer::uptime_ms()-start<100);
            return false;
        };
        gctl=0;
        bool ok=wait_reset(false);
        if(ok){
            sched::sleep_ms(10); // minimum link reset assertion time
            gctl=1;
            ok=wait_reset(true);
        }
        if(ok){
            sched::sleep_ms(10); // allow codec presence detection (>521 us)
            unsigned mask=statests&0x7fff;
            kprintf("  HDA %04x:%04x: reset OK, codec mask=0x%x, output streams=%u\n",
                d.vendor,d.device,mask,(caps>>12)&15);
            HdaTestRoute route;
            discover_codecs(r,mask,playback_test?&route:nullptr);
            if(playback_test)run_hda_test(d,r,caps,route,fenced[i]);
        }else kprintf("  HDA %04x:%04x: reset timeout\n",d.vendor,d.device);
        gctl=0; // leave experimental controller quiescent
        bool stopped=wait_reset(false);
        if(!stopped)kprintf("  HDA: final reset timeout\n");
        if(!stopped)fenced[i]=true;
        pci::write16(d,4,stopped&&!fenced[i]?cmd:cmd&~4u);
    }
    if(!found)kprintf("  HDA: no controller\n");
}
bool available(){return ready;}
bool busy(){return running;}
const char* status(){return state;}
bool play_async(const char* path){
    if(!ready||running||!path||!*path||strlen(path)>=sizeof(request))return false;
    memcpy(request,path,strlen(path)+1);cancelled=false;running=true;state="prehravam";
    sched::spawn_kernel("audio",worker,nullptr);return true;
}
void stop(){if(running)cancelled=true;}
}
