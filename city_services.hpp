#pragma once
#include "city_economy.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace city {

// Accelerated fictional city-management simulation. No real utility
// procedures or crowd-control tactics are represented by these metrics.
enum class CivicDecision { Dialogue, Renewal, EndEvent };
struct Utility {
    int funding=1;          // 0 reduced, 1 normal, 2 enhanced
    int upgrade=0;          // infrastructure modernization stage 0..3
    float reliability=92.f;
    float outage=0.f;       // remaining game seconds
    int incidents=0;
};
struct EmergencyTeam {
    int funding=1;
    int calls=0;
    int completed=0;
};
struct MunicipalChanges {
    int newOutages=0;
    int restored=0;
    bool newProtest=false;
    bool naturalConclusion=false;
};
struct CityServices {
    static constexpr int utilityCount=4;
    static constexpr int emergencyCount=3;
    std::array<Utility,utilityCount> utilities{};
    std::array<EmergencyTeam,emergencyCount> teams{};
    float complaints=8.f;   // fictional complaint index 0..100
    float pressure=10.f;
    bool protestActive=false;
    int participants=0;
    float protestTimer=0.f, protestCooldown=65.f;
    int demonstrations=0, dialogueCount=0, renewalCount=0, endedCount=0;
    int civicClaims=0, repairs=0;
    int lastDecision=-1;    // 0 dialogue, 1 service renewal, 2 firm administrative end
    float incidentCheck=38.f;
    int nextUtility=0;

    static constexpr int repairCost(int i) { return 2000+400*i; }
    static constexpr int upgradeCost(int stage) { return 3200+1600*stage; }
    static constexpr int policyCost(CivicDecision d) {
        return d==CivicDecision::Dialogue ? 900 : d==CivicDecision::Renewal ? 5200 : 2600;
    }
    int outages() const {
        int n=0; for(const auto& u:utilities) if(u.outage>0.f) ++n; return n;
    }
    float availability(int i) const {
        if(i<0||i>=utilityCount) return 100.f;
        const auto& u=utilities[i];
        return u.outage>0.f?std::min(u.reliability,35.f):u.reliability;
    }
    float averageAvailability() const {
        float total=0; for(int i=0;i<utilityCount;++i) total+=availability(i);
        return total/utilityCount;
    }
    float runningCost() const {
        float result=0.f;
        for(const auto& u:utilities) result+=u.funding==0?.60f:u.funding==1?1.40f:3.f;
        for(const auto& t:teams) result+=t.funding==0?.25f:t.funding==1?.90f:2.4f;
        return result;
    }
    // The existing global emergency-services policy remains effective as
    // well as separate funding for ambulance, fire and rescue teams.
    int capacity(int team,const Municipal& m) const {
        if(team<0||team>=emergencyCount) return 2;
        if(m.treasury<1000.f) return 1;
        return std::clamp(1+teams[team].funding+m.serviceExtra(),1,4);
    }
    void called(int team) { if(team>=0&&team<emergencyCount) ++teams[team].calls; }
    void completed(int team) { if(team>=0&&team<emergencyCount) ++teams[team].completed; }
    bool setUtilityFunding(int i,int level) {
        if(i<0||i>=utilityCount||level<0||level>2) return false;
        utilities[i].funding=level; return true;
    }
    bool setTeamFunding(int i,int level) {
        if(i<0||i>=emergencyCount||level<0||level>2) return false;
        teams[i].funding=level; return true;
    }
    bool repair(int i,Municipal& m) {
        if(i<0||i>=utilityCount) return false;
        auto& u=utilities[i];
        if(u.outage<=0.f||m.treasury<repairCost(i)) return false;
        m.treasury-=repairCost(i);
        u.outage=0.f;u.reliability=std::max(82.f,u.reliability);
        ++repairs; complaints=std::max(0.f,complaints-5.f);
        m.approval=std::min(100.f,m.approval+2.f);
        return true;
    }
    bool upgradeUtility(int i,Municipal& m) {
        if(i<0||i>=utilityCount) return false;
        auto& u=utilities[i];
        if(u.upgrade>=3||m.treasury<upgradeCost(u.upgrade)) return false;
        m.treasury-=upgradeCost(u.upgrade); ++u.upgrade;
        u.reliability=std::min(100.f,u.reliability+12.f);
        m.approval=std::min(100.f,m.approval+1.f);
        return true;
    }
    bool incident(int i) {
        if(i<0||i>=utilityCount) return false;
        auto& u=utilities[i];
        if(u.outage>0.f) return false;
        // Abstract network performance event; no technical accident methods.
        u.outage=std::max(16.f,42.f-9.f*u.funding-5.f*u.upgrade);
        u.reliability=std::max(25.f,u.reliability-19.f);
        ++u.incidents;
        complaints=std::min(100.f,complaints+9.f);
        return true;
    }
    void openProtest() {
        if(protestActive) return;
        protestActive=true;
        participants=std::clamp(15+static_cast<int>(pressure*.65f),15,80);
        protestTimer=100.f;
        ++demonstrations;
    }
    void concludeNaturally() {
        if(!protestActive) return;
        protestActive=false;participants=0;protestTimer=0.f;
        protestCooldown=75.f;
        pressure=std::max(0.f,pressure-8.f);
    }
    bool choose(CivicDecision d,Municipal& m) {
        if(!protestActive||m.treasury<policyCost(d)) return false;
        m.treasury-=policyCost(d);
        switch(d) {
            case CivicDecision::Dialogue:
                ++dialogueCount;lastDecision=0;
                complaints=std::max(0.f,complaints-12.f);
                pressure=std::max(0.f,pressure-24.f);
                m.approval=std::min(100.f,m.approval+6.f);
                protestCooldown=125.f;
                break;
            case CivicDecision::Renewal:
                ++renewalCount;lastDecision=1;
                // Fund the weakest utility, not just a public-relations bonus.
                {
                    int weakest=0;
                    for(int i=1;i<utilityCount;++i) if(availability(i)<availability(weakest)) weakest=i;
                    Utility& u=utilities[weakest];
                    if(u.outage>0) {u.outage=0; ++repairs;}
                    u.reliability=std::max(90.f,u.reliability);
                    u.funding=std::max(1,u.funding);
                }
                complaints=std::max(0.f,complaints-24.f);
                pressure=std::max(0.f,pressure-35.f);
                m.approval=std::min(100.f,m.approval+9.f);
                protestCooldown=150.f;
                break;
            case CivicDecision::EndEvent:
                // A high-level fictional administrative decision only. No
                // operations, force instructions, targeting, or injuries.
                ++endedCount;lastDecision=2;
                civicClaims+=6;
                complaints=std::min(100.f,complaints+24.f);
                pressure=std::min(100.f,pressure+12.f);
                m.approval=std::max(0.f,m.approval-18.f);
                protestCooldown=45.f; // grievances remain unresolved
                break;
        }
        protestActive=false;participants=0;protestTimer=0.f;
        return true;
    }

    MunicipalChanges tick(float dt,Municipal& m) {
        MunicipalChanges changes;
        if(!std::isfinite(dt)||dt<=0.f) return changes;
        dt=std::min(dt,120.f);
        m.treasury=std::max(0.f,m.treasury-runningCost()*dt);
        for(auto& u:utilities) {
            if(u.outage>0.f) {
                u.outage=std::max(0.f,u.outage-dt);
                if(u.outage==0.f) { u.reliability=std::max(u.reliability,65.f);++changes.restored; }
            }
            float target=(u.funding==0?49.f:u.funding==1?91.f:98.f)+5.f*u.upgrade;
            if(m.treasury<1000.f) target-=23.f;
            if(u.outage>0.f) target-=32.f;
            target=std::clamp(target,20.f,100.f);
            u.reliability=std::clamp(u.reliability+(target-u.reliability)*std::min(dt*.025f,1.f),0.f,100.f);
        }
        // Low upkeep and low funding raise the probability of a simulated
        // disruption, using deterministic game time rather than random spikes.
        incidentCheck-=dt;
        if(incidentCheck<=0.f) {
            incidentCheck=35.f;
            int candidate=-1;
            for(int j=0;j<utilityCount;++j) {
                int i=(nextUtility+j)%utilityCount;
                if(utilities[i].outage<=0.f&&utilities[i].reliability<70.f&&
                   (candidate<0||utilities[i].reliability<utilities[candidate].reliability)) candidate=i;
            }
            if(candidate>=0) {
                if(incident(candidate)) ++changes.newOutages;
                nextUtility=(candidate+1)%utilityCount;
            }
        }
        const float serviceLoss=100.f-averageAvailability();
        const float complaintTarget=std::clamp(serviceLoss*.8f+outages()*8.f+
            (m.supply==Supply::Shortage?18.f:0.f)+std::min(30.f,civicClaims*.7f),0.f,100.f);
        complaints=std::clamp(complaints+(complaintTarget-complaints)*std::min(dt*.018f,1.f),0.f,100.f);
        // Existing budget/approval model is retained; outages cost public
        // approval gradually. Repairs reduce that loss in actual gameplay.
        m.approval=std::clamp(m.approval-dt*(outages()*.11f+complaints*.002f),0.f,100.f);
        const float desired=std::clamp((100.f-m.approval)*.65f+complaints*.52f,0.f,100.f);
        pressure=std::clamp(pressure+(desired-pressure)*std::min(dt*.035f,1.f),0.f,100.f);
        if(protestActive) {
            protestTimer-=dt;
            if(protestTimer<=0.f) { concludeNaturally();changes.naturalConclusion=true; }
        } else {
            protestCooldown=std::max(0.f,protestCooldown-dt);
            if(protestCooldown==0.f&&pressure>=48.f) {
                openProtest();changes.newProtest=true;
            }
        }
        return changes;
    }
};
} // namespace city
