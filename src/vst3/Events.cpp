#include "Plugin.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include <algorithm>
namespace cumulus {
void Processor::events(ProcessData& data) {
    auto& scheduler=engine.scheduler;
    // Offsets are always relative to this callback. Rebase even after seeks,
    // loops, process-mode changes and zero-frame parameter flushes.
    scheduler.begin(data.numSamples);
    auto changes=data.inputParameterChanges;
    if(!changes) return;
    auto count=changes->getParameterCount();
    if(count<0 || count>laneCount) ++scheduler.invalid;
    for(int i=0;i<std::min(laneCount,count);++i) {
        auto q=changes->getParameterData(i);
        if(!q) {++scheduler.invalid; continue;}
        int n=q->getPointCount();
        if(!n) continue;
        auto read=[](void* src,int index,int& offset,double& value) {
            return static_cast<IParamValueQueue*>(src)->getPoint(index,offset,value)==kResultOk;
        };
        scheduler.bind(q->getParameterId(),{q,read,n});
#ifdef CUMULUS_NATIVE_TRACE
        int off; double value;
        for(int j=0;j<std::min<int64>(n,2LL*std::max(1,data.numSamples));++j)
            if(read(q,j,off,value)) trace.point(q->getParameterId(),off,value);
#endif
    }
}
}
