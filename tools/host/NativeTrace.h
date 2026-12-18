#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <cstdint>

namespace cumulus {
// Diagnostic builds only. One writer in process(), dump after processing ends.
struct NativeTrace {
    struct Sample { float left,right,outLeft,outRight; };
    Sample audio[44100*10]{};
    unsigned size{};
    const char* path=std::getenv("CUMULUS_TRACE_AUDIO");
    void sample(float left,float right,float l,float r) noexcept {
        if(!path) return;
        if(size==44100*10) {overflow=true; return;}
        audio[size++]={left,right,l,r};
    }
    struct Recall {
        unsigned block;
        double position,pitch;
        int positionAt=-1,pitchAt=-1;
        double nextPosition{},nextPitch{};
    };
    Recall recalls[16]{};
    unsigned nRecall{};
    void recall(double p,double pitch) noexcept {
        if(nRecall==16) {overflow=true; return;}
        recalls[nRecall++]={count,p,pitch};
    }
    void observe(int offset,double p,double pitch) noexcept {
        if(!nRecall) return;
        auto& r=recalls[nRecall-1];
        if(r.block!=count) return;
        if(p!=r.position && r.positionAt<0) {r.positionAt=offset; r.nextPosition=p;}
        if(pitch!=r.pitch && r.pitchAt<0) {r.pitchAt=offset; r.nextPitch=pitch;}
    }
    struct Block { int64_t usec; int frames; bool bypass; };
    struct Point { unsigned block, id; int offset; double value; };
    Block blocks[131072]{};
    Point points[65536]{};
    unsigned count{}, events{};
    std::atomic<unsigned> echoes{};
    bool overflow{};
    void point(unsigned id,int offset,double value) noexcept {
        if(events==65536) {overflow=true; return;}
        points[events++]={count,id,offset,value};
    }
    void block(int frames,bool bypass) noexcept {
        if(count==131072) {overflow=true; return;}
        using namespace std::chrono;
        blocks[count++]={duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count(),frames,bypass};
    }
    ~NativeTrace() {
        if(!count && !events) return;
        if(path && size) {
            char target[4096];
            if(std::getenv("CUMULUS_PER_INSTANCE")) {
                std::snprintf(target,sizeof target,"%s-%p.f32",path,static_cast<void*>(this));
                path=target;
                std::fprintf(stderr,"AUDIO %s\n",path);
            }
            if(auto file=std::fopen(path,"wb")) {
                if(std::fwrite(audio,sizeof(Sample),size,file)!=size) overflow=true;
                std::fclose(file);
            } else overflow=true;
        }
        for(unsigned i=0;i<nRecall;++i) {
            auto& r=recalls[i];
            std::fprintf(stderr,"RECALL %u %.17g %.17g %d %d %.17g %.17g\n",
                r.block,r.position,r.pitch,r.positionAt,r.pitchAt,r.nextPosition,r.nextPitch);
        }
        std::fprintf(stderr,"CMLS_BEGIN\nE %u\n",echoes.load());
        if(overflow) std::fprintf(stderr,"overflow\n");
        for(unsigned i=0;i<events;i++) {
            auto p=points[i];
            std::fprintf(stderr,"Q %u %u %u %d %.17g\n",p.block,i,p.id,p.offset,p.value);
        }
        for(unsigned i=0;i<count;i++) {
            auto b=blocks[i];
            std::fprintf(stderr,"P %u %lld %d %d\n",i,(long long)b.usec,b.frames,int(b.bypass));
        }
        std::fprintf(stderr,"CMLS_END\n");
    }
};
}
