// Portable verification of the exported city and shared, engine-independent gameplay.
#include "../Source/GTALipetsk/Private/CityLayout.generated.inl"
#include "../../city_economy.hpp"
#include "../../city_services.hpp"
#include "../../city_roadworks.hpp"
#include <cassert>
#include <iostream>
#include <iterator>
int main(){
 using namespace lipetsk_layout;
 static_assert(std::size(Points)>=10&&std::size(Roads)>=10&&std::size(Stations)==3);
 city::Graph graph(std::size(Points));
 for(auto& e:Roads){assert(e.a>=0&&e.b>=0&&e.a<(int)std::size(Points)&&e.b<(int)std::size(Points)&&e.length>0&&e.halfWidth>0);graph[e.a].push_back({e.b,e.length});graph[e.b].push_back({e.a,e.length});}
 for(size_t i=0;i<std::size(Points);++i)assert(!city::shortestRoute(graph,0,(int)i).nodes.empty());
 for(auto& b:Buildings)assert(b.w>0&&b.d>0&&b.h>0);
 city::Municipal gov;city::CityServices services;city::Roadworks works;works.reset(std::size(Roads));
 int eligible=-1;for(int e=0;e<(int)std::size(Roads);++e){if(Roads[e].length<45||e==LotEdge||Points[Roads[e].a].border||Points[Roads[e].b].border)continue;city::Graph detour=graph;auto& ab=detour[Roads[e].a];auto& ba=detour[Roads[e].b];ab.erase(std::remove_if(ab.begin(),ab.end(),[&](auto v){return v.to==Roads[e].b;}),ab.end());ba.erase(std::remove_if(ba.begin(),ba.end(),[&](auto v){return v.to==Roads[e].a;}),ba.end());if(!city::shortestRoute(detour,Roads[e].a,Roads[e].b).nodes.empty()){eligible=e;break;}}
 assert(eligible>=0&&works.begin(eligible,Roads[eligible].length,true,gov.treasury,gov.approval));assert(works.pause(eligible,gov.approval));works.tick(eligible,Roads[eligible].length,300);assert(works.sites[eligible].progress==0);assert(works.resume(eligible));works.tick(eligible,Roads[eligible].length,300);assert(works.release(eligible,gov.approval));
 assert(services.incident(0)&&services.repair(0,gov));assert(services.setTeamFunding(1,2)&&services.capacity(1,gov)>=3);
 gov.setSupply(city::Supply::Shortage);auto fill=city::refuel(gov,0,50,5,5000);assert(fill.liters==5&&gov.unitPrice()==91);
 services.openProtest();float old=gov.approval;assert(services.choose(city::CivicDecision::EndEvent,gov)&&gov.approval<old);
 std::cout<<"Verified exported world: "<<std::size(Points)<<" nodes, "<<std::size(Roads)<<" segments, "<<std::size(Buildings)<<" buildings, "<<std::size(Trees)<<" trees, "<<std::size(Stations)<<" stations; gameplay model checks passed. UE compilation/render not tested.\n";
}
