#pragma once
#include "city_tools.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace city {
enum class RepairState { Available, Active, Paused, Ready, Complete };
struct Repair {
    RepairState state=RepairState::Available;
    float progress=0.f;
    float cost=0.f;
};
struct Roadworks {
    static constexpr int limit=3;
    std::vector<Repair> sites;
    void reset(std::size_t n) { sites.assign(n,{}); }
    bool valid(int i) const { return i>=0 && i<(int)sites.size(); }
    bool closed(int i) const {
        if(!valid(i))return false;
        auto s=sites[i].state;
        return s==RepairState::Active||s==RepairState::Paused||s==RepairState::Ready;
    }
    int closedCount() const { int n=0; for(int i=0;i<(int)sites.size();++i)n+=closed(i); return n; }
    static float price(float length) {return 6000.f+std::ceil(length*65.f/100.f)*100.f;}
    bool begin(int i,float length,bool alternate,float& treasury,float& approval) {
        if(!valid(i)||sites[i].state!=RepairState::Available||closedCount()>=limit||!alternate||length<45.f||treasury<price(length))return false;
        float cost=price(length); treasury-=cost; approval=std::max(0.f,approval-2.f);
        sites[i]={RepairState::Active,0.f,cost};return true;
    }
    bool pause(int i,float& approval) {
        if(!valid(i)||sites[i].state!=RepairState::Active)return false;
        sites[i].state=RepairState::Paused;approval=std::max(0.f,approval-1.f);return true;
    }
    bool resume(int i) {
        if(!valid(i)||sites[i].state!=RepairState::Paused)return false;
        sites[i].state=RepairState::Active;return true;
    }
    bool release(int i,float& approval) {
        if(!valid(i)||sites[i].state!=RepairState::Ready)return false;
        sites[i].state=RepairState::Complete;approval=std::min(100.f,approval+6.f);return true;
    }
    bool cancel(int i,float& approval) {
        if(!closed(i))return false;
        sites[i]={};approval=std::max(0.f,approval-3.f);return true; // no refund
    }
    void tick(int i,float length,float dt) {
        if(!valid(i)||sites[i].state!=RepairState::Active||!std::isfinite(dt)||dt<=0.f)return;
        Repair& r=sites[i];
        r.progress=std::min(1.f,r.progress+dt/(25.f+length*.30f));
        if(r.progress>=1.f)r.state=RepairState::Ready;
    }
};
}
