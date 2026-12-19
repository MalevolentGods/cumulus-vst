#include "engine/Exchange.h"
#include <memory>
#include <cstdlib>
using namespace cumulus;
static void require(bool ok){ if (!ok) std::abort(); }
int main() {
    auto pool=std::make_unique<Exchange>();
    auto working=pool->acquire().value();
    pool->writable(working).front()=std::byte{42};
    pool->seal(working);
    Session s;
    s.active.held=working;
    pool->publish(s);
    auto pin=pool->pin();
    auto next=pool->detach(working,bankBytes).value();
    require(pool->writable(next).front()==std::byte{42});
    pool->writable(next).front()=std::byte{0};
    pool->publish(Session{});
    pool->release(working);
    for(int i=0;i<6;++i) require(bool(pool->acquire()));
    require(!pool->acquire());
    require(pool->read(*pin->active.held).front()==std::byte{42});
    pin.release();
    auto recycled=pool->acquire().value();
    require(recycled.bank==working.bank && recycled.generation!=working.generation);
    require(pool->read(working).empty());
    require(!pool->detach(next,bankBytes+1));
}
