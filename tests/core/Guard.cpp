#include "host/CallbackGuard.h"
using namespace cumulus;
int main() {
    for(unsigned i=0;i<=unsigned(Trap::LazyInit);++i)
        if(!CallbackGuard::detects(Trap(i))) return i+1;
}
