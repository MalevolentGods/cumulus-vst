#include "Clouds.h"
namespace cumulus {
void Runtime::Impl::loop(const clouds::Parameters& p) {
    if(qualities[quality].reduced()) looper.Play(compact,p,&output[0].l,16,timing.tap);
    else looper.Play(ring,p,&output[0].l,32,timing.tap);
}
}
