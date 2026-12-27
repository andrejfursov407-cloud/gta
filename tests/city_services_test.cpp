#include "../city_services.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <limits>
int main() {
    city::Municipal m;
    city::CityServices s;
    assert(s.utilityCount==4&&s.emergencyCount==3);
    assert(s.outages()==0&&s.averageAvailability()==92.f);
    assert(s.capacity(0,m)==2&&s.capacity(1,m)==2&&s.capacity(2,m)==2);
    assert(s.setTeamFunding(0,2)&&s.capacity(0,m)==3&&s.capacity(1,m)==2);
    m.services=2;assert(s.capacity(0,m)==4&&s.capacity(1,m)==3);
    s.called(0);s.called(0);s.completed(0);
    assert(s.teams[0].calls==2&&s.teams[0].completed==1&&s.teams[1].calls==0);
    assert(!s.setTeamFunding(5,1)&&!s.setUtilityFunding(0,-1));
    float treasury=m.treasury;
    auto changes=s.tick(5,m);
    assert(m.treasury<treasury&&changes.newOutages==0);
    assert(s.setUtilityFunding(0,0));
    // Underfunding can trigger a real game incident; deterministic timer.
    for(int i=0;i<30&&s.utilities[0].incidents==0;++i)s.tick(2.f,m);
    assert(s.utilities[0].incidents>0&&s.utilities[0].outage>0.f&&s.outages()==1);
    assert(s.availability(0)<=35.f);
    treasury=m.treasury;
    assert(s.repair(0,m)&&s.outages()==0&&s.repairs==1&&m.treasury==treasury-s.repairCost(0));
    assert(!s.repair(0,m));
    assert(s.upgradeUtility(0,m)&&s.utilities[0].upgrade==1);
    assert(s.upgradeUtility(0,m)&&s.upgradeUtility(0,m)&&!s.upgradeUtility(0,m));
    // Normal restoration timer without direct intervention.
    assert(s.incident(3));
    changes=s.tick(60,m);
    assert(s.utilities[3].outage==0.f&&changes.restored>0);
    // Budget limits do not allow further repair or upgrade purchases.
    m.treasury=0;assert(s.capacity(0,m)==1&&s.capacity(2,m)==1);
    assert(s.incident(2));
    assert(!s.repair(2,m)&&!s.upgradeUtility(2,m));
    // Civil event automatically emerges from prolonged low trust and high
    // complaints. All responses are administrative policies with tradeoffs.
    m.treasury=50000;m.approval=15;m.supply=city::Supply::Shortage;
    s.pressure=95;s.complaints=90;s.protestCooldown=0;
    changes=s.tick(1,m);
    assert(changes.newProtest&&s.protestActive&&s.participants>0);
    treasury=m.treasury;float approval=m.approval;float complaints=s.complaints;
    assert(s.choose(city::CivicDecision::EndEvent,m));
    assert(!s.protestActive&&s.endedCount==1&&s.civicClaims==6);
    assert(m.treasury==treasury-s.policyCost(city::CivicDecision::EndEvent)&&m.approval<approval&&s.complaints>complaints);
    assert(!s.choose(city::CivicDecision::Dialogue,m));
    s.openProtest();approval=m.approval;complaints=s.complaints;
    assert(s.choose(city::CivicDecision::Dialogue,m)&&s.dialogueCount==1);
    assert(m.approval>approval&&s.complaints<complaints&&!s.protestActive);
    s.openProtest();const float avail=s.averageAvailability();approval=m.approval;
    assert(s.choose(city::CivicDecision::Renewal,m)&&s.renewalCount==1);
    assert(s.averageAvailability()>=avail&&m.approval>approval);
    s.openProtest();m.treasury=0;
    assert(!s.choose(city::CivicDecision::Dialogue,m)&&s.protestActive);
    m.treasury=50000;changes=s.tick(110,m);
    assert(changes.naturalConclusion&&!s.protestActive);
    const auto old=s.averageAvailability();
    s.tick(std::numeric_limits<float>::quiet_NaN(),m);assert(s.averageAvailability()==old);
    return 0;
}
