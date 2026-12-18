#include "Clouds.h"
namespace cumulus {
void Runtime::Impl::stretch(const clouds::Parameters& p) {
    auto render=[&](auto* source) {
        stretcher.Play(source,p,&output[0].l,qualities[quality].framesPerMs,timing.sweep);
        stretcher.LoadCorrelator(source);
        // Each slice processes at least a quarter of the bounded search.
        for(int i=0;i<4 && !search.done();++i) search.EvaluateSomeCandidates();
    };
    if(qualities[quality].reduced()) render(compact);
    else render(ring);
}
}
