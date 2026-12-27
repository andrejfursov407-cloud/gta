#include "../city_roadworks.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>

int main() {
    city::Roadworks r;r.reset(5);
    float budget=50000.f,approval=70.f;
    float old=budget;
    assert(!r.begin(0,100,false,budget,approval));
    assert(budget==old);
    assert(r.begin(0,100,true,budget,approval));
    assert(r.closed(0));
    assert(budget==old-city::Roadworks::price(100));
    assert(approval==68.f);
    assert(!r.begin(0,100,true,budget,approval));
    r.tick(0,100,10);
    float done=r.sites[0].progress;assert(done>0.f && done<1.f);
    assert(r.pause(0,approval));r.tick(0,100,1000);
    assert(r.closed(0)&&r.sites[0].progress==done);
    assert(!r.release(0,approval));
    assert(r.resume(0));r.tick(0,100,1000);
    assert(r.sites[0].state==city::RepairState::Ready&&r.closed(0));
    assert(r.release(0,approval));assert(!r.closed(0));
    assert(r.sites[0].state==city::RepairState::Complete);
    assert(r.begin(1,45,true,budget,approval));assert(r.begin(2,45,true,budget,approval));
    assert(r.begin(3,45,true,budget,approval));
    assert(!r.begin(4,45,true,budget,approval));
    old=budget;assert(r.cancel(1,approval));assert(!r.closed(1));assert(budget==old);
    r.reset(0);assert(r.closedCount()==0);
}
