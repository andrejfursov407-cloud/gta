#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace city {
enum class Supply { Normal, Limited, Shortage };
// Fictional, accelerated game economy, not real-world logistics.
struct Municipal {
    static constexpr int stationCount = 3;
    static constexpr float stationCapacity = 800.f;
    float treasury = 150000.f;
    float approval = 76.f;
    int taxes = 1;      // reduced, standard, increased
    int services = 1;   // baseline always maintained
    int transit = 1;
    int upkeep = 1;
    int priceLevel = 1;
    Supply supply = Supply::Normal;
    std::array<float,stationCount> fuel{{520.f,610.f,580.f}};
    float salaryTimer = 0.f;
    int period = 1;
    float periodTimer = 0.f;
    int deliveriesRestored = 0;

    float fuelTotal() const { float sum=0.f; for(float f:fuel) sum+=f; return sum; }
    int unitPrice() const {
        int base = priceLevel == 0 ? 49 : priceLevel == 2 ? 72 : 59;
        int surcharge = supply == Supply::Shortage ? 32 : supply == Supply::Limited ? 13 : 0;
        return base+surcharge;
    }
    float fillLimit() const { return supply==Supply::Shortage?5.f:supply==Supply::Limited?15.f:50.f; }
    float cooldown() const { return supply==Supply::Shortage?30.f:supply==Supply::Limited?8.f:1.f; }
    int busTarget() const { return std::max(2, (transit==0?3:transit==1?7:12) - (supply==Supply::Shortage?3:supply==Supply::Limited?1:0)); }
    int serviceExtra() const {return services==2 && treasury>1000.f?1:0;}
    void setSupply(Supply s) {
        if (s==supply) return;
        supply=s;
        // A sandbox scenario instantly establishes simulated scarce inventory.
        if (s==Supply::Shortage) {
            for(float& f:fuel) f=std::min(f,18.f);
            approval=std::max(0.f,approval-12.f);
        }
    }
    void tick(float dt) {
        if (!std::isfinite(dt) || dt<=0) return;
        float replenish=supply==Supply::Normal?4.0f:supply==Supply::Limited?1.45f:0.03f;
        float demand=1.5f+.25f*transit-(priceLevel==2?.18f:0.f);
        if(treasury<1000.f) replenish*=.45f;
        for(float& stock:fuel) stock=std::clamp(stock+(replenish-demand)*dt,0.f,stationCapacity);
        float income=(taxes==0?32.f:taxes==1?54.f:78.f) + (priceLevel==2?5.f:priceLevel==0?-5.f:0.f);
        float cost=10.f+6.f*services+5.f*transit+4.f*upkeep+(supply==Supply::Normal?11.f:supply==Supply::Limited?5.f:1.f);
        treasury=std::clamp(treasury+(income-cost)*dt,0.f,99999999.f);
        float target=80.f+(1-taxes)*9.f+(services-1)*6.f+(transit-1)*4.f+(upkeep-1)*7.f+(1-priceLevel)*5.f;
        target-=supply==Supply::Shortage?25.f:supply==Supply::Limited?11.f:0.f;
        if(fuelTotal()<90.f) target-=12.f;
        if(treasury<2000.f) target-=9.f;
        target=std::clamp(target,0.f,100.f);
        approval=std::clamp(approval+(target-approval)*std::min(dt*.025f,1.f),0.f,100.f);
        periodTimer+=dt;
        if(periodTimer>=60.f){periodTimer=std::fmod(periodTimer,60.f);++period;}
    }
    bool restock() {
        if(treasury<6500.f) return false;
        treasury-=6500.f;
        for(float& stock:fuel) stock=std::min(stationCapacity,stock+350.f);
        ++deliveriesRestored;
        approval=std::min(100.f,approval+4.f);
        return true;
    }
    bool investUpkeep() {
        if(treasury<4000.f) return false;
        treasury-=4000.f;
        upkeep=std::min(2,upkeep+1);
        approval=std::min(100.f,approval+5.f);
        return true;
    }
};
struct FillResult {float liters=0.f; int cost=0;};
inline FillResult refuel(Municipal& city, int station, float tank, float current, int cash) {
    if(station<0||station>=Municipal::stationCount||cash<=0||!std::isfinite(tank)||!std::isfinite(current)||tank<=0) return {};
    int price=city.unitPrice();
    float liters=std::min({std::max(0.f,tank-current),city.fuel[station],city.fillLimit(),cash/(float)price});
    liters=std::floor(liters*10.f+0.0001f)/10.f;
    if(liters<.1f)return {};
    int cost=static_cast<int>(std::ceil(liters*price-0.0001f));
    if(cost>cash)return {};
    city.fuel[station]=std::max(0.f,city.fuel[station]-liters);
    city.treasury=std::min(99999999.f,city.treasury+cost*.12f);
    return {liters,cost};
}
inline float fuelUse(float speed, float throttle, float dt) {
    if(!std::isfinite(speed)||!std::isfinite(throttle)||!std::isfinite(dt)||dt<=0) return 0.f;
    return dt*(.008f+std::fabs(speed)*.016f+std::max(0.f,throttle)*.035f);
}
} // namespace city
