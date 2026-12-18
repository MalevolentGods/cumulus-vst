#include "engine/Session.h"
using namespace cumulus;
int main() {
    Session s;
    return s.bypass || s.point || s.generation || s.active.frozen() ||
        s.active.mode || s.active.quality || s.recovery!=Recovery::None ||
        s.active.values!=std::array<double,9>{.2,.4,.5,.2,.5,.45,.35,0,0};
}
