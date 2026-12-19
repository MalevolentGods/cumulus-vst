#include "Scheduler.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace cumulus {
void Scheduler::begin(int n) {
    frames=n;
    std::fill_n(lanes,laneCount,Lane{});
}
void Scheduler::bind(uint32_t id,Queue q) {
    if(id<100 || id>lastParameter || q.count<=0 || !q.read || lanes[id-100].queue.read) {
        ++invalid;
        return;
    }
    auto& l=lanes[id-100];
    l.queue=q;
    l.before=-1;
    if(q.count>2LL*std::max(1,frames)) {
        ++invalid;
        l.index=q.count-1;
        if(id==110) {gate=false; return;}
    }
    fetch(l);
}
void Scheduler::fetch(Lane& l) {
    l.ready=false;
    while(l.index<l.queue.count) {
        int offset;
        double value;
        if(!l.queue.read(l.queue.source,l.index++,offset,value) ||
           offset<0 || offset>=std::max(1,frames) || offset<l.before || !std::isfinite(value)) {
            ++invalid;
            if(&l==lanes+10) gate=false;
            continue;
        }
        l.next=offset;
        l.value=std::clamp(value,0.,1.);
        l.ready=true;
        return;
    }
}
void Scheduler::advance(Session& s,int offset) {
    crossing=false;
    for(int id:order) {
        auto& l=lanes[id];
        if(!l.ready) continue;
        if(continuous(id) && offset==0) l.previous=id<9?s.active.values[id]:s.active.scatter[id-14];
        while(l.ready && l.next==offset) {
            apply(s,id,l.value);
            l.previous=l.value;
            l.before=l.next;
            fetch(l);
        }
        if(continuous(id) && !handoff[id] && l.ready && l.before!=offset) {
            double ramp=l.previous+(l.value-l.previous)*double(offset-l.before)/(l.next-l.before);
            (id<9?s.active.values[id]:s.active.scatter[id-14])=ramp;
        }
    }
}
}
