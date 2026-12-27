#include "../city_economy.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
int main() {
    city::Municipal s;
    assert(s.unitPrice()==59 && s.fuelTotal()>1000);
    float before=s.fuel[0]; auto a=city::refuel(s,0,50,20,2000);
    assert(a.liters==30 && a.cost==1770 && s.fuel[0]==before-30);
    assert(city::refuel(s,-1,50,0,500).liters==0);
    assert(city::refuel(s,0,50,50,500).liters==0);
    auto budget=city::refuel(s,0,50,10,31);assert(budget.cost<=31&&budget.liters>0);
    float approval=s.approval;s.setSupply(city::Supply::Shortage);
    assert(s.fuelTotal()<=54 && s.unitPrice()>59 && s.approval<approval);
    auto shortFill=city::refuel(s,0,50,0,5000);assert(shortFill.liters<=5 && shortFill.liters>0);
    s.tick(60);assert(s.fuelTotal()==0);
    assert(city::refuel(s,1,50,0,5000).liters==0);
    assert(s.restock() && s.fuelTotal()>1000);
    s.setSupply(city::Supply::Normal);float stock=s.fuelTotal();s.tick(8);assert(s.fuelTotal()>stock);
    s.services=2;assert(s.serviceExtra()==1);
    s.treasury=0;assert(!s.restock() && !s.investUpkeep() && s.serviceExtra()==0);
    assert(city::fuelUse(20,1,1)>city::fuelUse(0,0,1));
    return 0;
}
