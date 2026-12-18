#include "engine/Runtime.h"
#include "host/CallbackGuard.h"
#include <cstdlib>
int main() {
    using namespace cumulus;
    Runtime a(42),b(1);
    if(a.randomState()!=42 || b.randomState()!=1 || a.valid() || b.head()) return 1;
    CallbackGuard guard;
    a.reset(3735928559u);
    return guard.violations() || b.randomState()!=1 || a.randomState()!=3735928559u ||
           a.starts() || a.drops() || a.head() || a.valid();
}
