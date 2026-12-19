#import <Cocoa/Cocoa.h>
#include "Rig.h"
#include "public.sdk/source/common/memorystream.h"
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>
#include "Pacer.h"

namespace {
struct Interval { uint64_t start,mid,end,deadline; };
struct Panel {
    NSWindow* window=nil;
    IPtr<IPlugView> view;
    void open(Rig& r) {
        view=owned(r.provider->getControllerPtr()->createView(ViewType::kEditor));
        ViewRect size;
        VERIFY(view && view->getSize(&size)==kResultOk);
        window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,size.getWidth(),size.getHeight())
            styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        window.releasedWhenClosed=NO;
        VERIFY(view->attached((__bridge void*)window.contentView,kPlatformTypeNSView)==kResultOk);
        [window display];
    }
    void close() {
        VERIFY(view->removed()==kResultOk);
        view=nullptr;
        [window close];
        window=nil;
    }
};

void prepare(Rig& r,int k,int block,const std::vector<float>& source) {
    auto& d=r.data;
    d.numSamples=64;
    d.inputs[0].silenceFlags=d.outputs[0].silenceFlags=0;
    r.events.clearQueue();
    // All 20 public lanes, including Sync, scatter, Tape, boost and Envelope (113–119).
    for(int lane=0;lane<20;++lane) {
        int32 index;
        auto q=r.events.addParameterData(100+lane,index);
        VERIFY(q);
        for(int i=0;i<64;++i) {
            double v=((block*64+i+lane*47+k*211)%4096)/4096.;
            if(lane==3 || lane==7 || lane==8) v=.92+.07*v;
            if(lane==5) v=.85+.14*v;
            if(lane==9) v=(block%1500>=750);
            if(lane==10) v=(i<16 && i%2==0);
            if(lane==11) v=((block/7500)%4)/3.;
            if(lane==12) v=block%37==3;
            if(lane==13) v=(block/500)%2;
            VERIFY(q->addPoint(i,v,index)==kResultOk);
        }
    }
    for(int i=0;i<64;++i) for(int c=0;c<2;++c)
        d.inputs[0].channelBuffers32[c][i]=source[2*(((block*64+i)/3+k*256000)%768000)+c];
}

uint64_t footprint() {
    task_vm_info_data_t info{};
    mach_msg_type_number_t n=TASK_VM_INFO_COUNT;
    VERIFY(task_info(mach_task_self(),TASK_VM_INFO,(task_info_t)&info,&n)==KERN_SUCCESS);
    return info.phys_footprint;
}
}

int stressMac(std::vector<std::unique_ptr<Rig>>& tracks,const char* path,int seconds) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        std::string dir(path);
        std::vector<float> source(768000*2);
        std::ifstream input(dir+"/input.f32",std::ios::binary);
        VERIFY(input.read((char*)source.data(),source.size()*sizeof(float)));
        // Allocate the host's point storage without calling process.
        for(int k=0;k<2;++k) prepare(*tracks[k],k,0,source);
        int blocks=seconds*1500;
        std::vector<Interval> log(blocks);
        std::atomic<int> progress{},ui{};
        std::atomic<bool> done{};
        Panel panels[2];
        std::ofstream events(dir+"/events.csv");
        events<<"block,action,value\n";
        std::thread watchdog([&]{
            int last=-1,previous=-1;
            while(!done) {
                std::this_thread::sleep_for(std::chrono::seconds(2));
                if(!done && (progress==last || ui==previous)) std::_Exit(124);
                last=progress;
                previous=ui;
            }
        });
        std::thread audio([&] {
            auto& a=*tracks[0];
            auto& b=*tracks[1];
            Pacer pace(true,96000);
            for(int i=0;i<blocks;++i) {
                pace.wait();
                prepare(a,0,i,source);
                prepare(b,1,i,source);
                auto start=mach_absolute_time();
                auto ra=a.audio->process(a.data);
                auto mid=mach_absolute_time();
                auto rb=b.audio->process(b.data);
                auto end=mach_absolute_time();
                log[i]={start,mid,end,pace.deadline};
                VERIFY(ra==kResultOk && rb==kResultOk);
                for(int j=0;j<64;++j) for(int c=0;c<2;++c)
                    VERIFY(std::isfinite(a.sample(j,c)) && std::isfinite(b.sample(j,c)));
                pace.finish();
                progress=i+1;
            }
            pace.stop();
            std::cout<<"periods "<<pace.periods<<" late "<<pace.late<<" max_wake_ns "<<pace.maxLate
                     <<" tick_ns "<<pace.timebase.numer<<"/"<<pace.timebase.denom<<std::endl;
        });
        int second=-1,seq=0;
        bool opened=false;
        while(progress<blocks) @autoreleasepool {
            ++ui;
            int block=progress.load();
            int now=block/1500;
            if(now!=second) {
                second=now;
                if(now%5==0) {
                    for(int k=0;k<2;++k) {
                        if(opened) panels[k].close();
                        else panels[k].open(*tracks[k]);
                    }
                    opened=!opened;
                    events<<block<<","<<(opened?"open":"close")<<","<<footprint()<<std::endl;
                }
                if(now%20==2) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    events<<block<<",stall,250\n";
                }
                if(now%20==19) {
                    int quality=(now/20+1)%4;
                    for(auto& r:tracks) {
                        FUnknownPtr<IConnectionPoint> link(r->provider->getComponentPtr());
                        auto msg=owned(new HostMessage);
                        msg->setMessageID("CMLS/1/quality");
                        auto attr=msg->getAttributes();
                        attr->setInt("sequence",++seq);
                        attr->setInt("quality",quality);
                        bool sent=false;
                        for(int j=0;j<20 && !sent;++j) {
                            attr->setInt("generation",r->status("generation"));
                            sent=link->notify(msg)==kResultOk;
                        }
                        VERIFY(sent);
                    }
                    events<<block<<",quality,"<<quality<<'\n';
                }
                for(auto& r:tracks) {
                    MemoryStream state;
                    VERIFY(r->provider->getComponentPtr()->getState(&state)==kResultOk);
                    VERIFY(state.getSize()>0 && state.getSize()<=524288);
                    events<<block<<",save,"<<state.getSize()<<'\n';
                }
                if(now && now%20==0) for(auto& r:tracks) VERIFY(r->status("quality")==now/20%4);
            }
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
        }
        audio.join();
        if(opened) for(auto& panel:panels) panel.close();
        done=true;
        watchdog.join();
        std::ofstream out(dir+"/ticks.bin",std::ios::binary);
        VERIFY(out.write((char*)log.data(),log.size()*sizeof(Interval)).flush());
        VERIFY(events.flush());
        return 0;
    }
}
