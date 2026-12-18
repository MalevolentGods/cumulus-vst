#pragma once
#include <mach/mach_time.h>
#include <cstdio>
#include <cstdint>

// Diagnostic only. Each instance owns its storage. No file access until
// teardown. Use with one instance to associate rows with the host trace.
namespace cumulus {
struct EventProfile {
    struct Row {
        uint64_t call, ticks[8];
        int frames;
    } rows[1024]{};
    unsigned count{};
    uint64_t calls{};
    Row* begin(int frames,bool changes) {
        auto i=calls++;
        if(count==1024 || (i>=48 && (!changes || frames!=1))) return nullptr;
        auto& r=rows[count++];
        r.call=i;
        r.frames=frames;
        return &r;
    }
    ~EventProfile() {
        if(!count) return;
        mach_timebase_info_data_t tb{};
        mach_timebase_info(&tb);
        std::fprintf(stderr,"call,frames,entry,queues,advance,hold,audio,state,display\n");
        for(unsigned i=0;i<count;++i) {
            auto& row=rows[i];
            std::fprintf(stderr,"%llu,%d",row.call,row.frames);
            for(unsigned j=1;j<8;++j) {
                auto t=row.ticks[j];
                std::fprintf(stderr,",%llu",t?(t-row.ticks[j-1])*tb.numer/tb.denom:0);
            }
            std::fputc('\n',stderr);
        }
    }
};
}
