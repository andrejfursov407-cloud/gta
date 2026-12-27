#include "../city_tools.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <set>
#include <sstream>
int main() {
    city::Graph g(5);
    auto link = [&](int a, int b, float w) {g[a].push_back({b,w});g[b].push_back({a,w});};
    link(0,1,1); link(1,2,2); link(0,2,10); link(2,3,3);
    auto r=city::shortestRoute(g,0,3);
    assert((r.nodes==std::vector<int>{0,1,2,3})); assert(r.length==6);
    assert(city::shortestRoute(g,0,4).nodes.empty());
    assert(city::shortestRoute(g,-1,0).nodes.empty());
    assert(city::shortestRoute(g,2,2).nodes==std::vector<int>{2});
    std::istringstream malformed("quality=19\nfps=0\nfullscreen=foo\nmouse_sensitivity=-10\nfps_counter=1\nquality=0\r\n");
    auto s=city::readSettings(malformed);
    assert(s.quality==0 && s.fps==30 && !s.fullscreen && s.mouseSensitivity==100 && s.fpsCounter && s.audioVolume==75 && s.radioVolume==60 && s.radioEnabled);
    s.quality=2; s.windowPreset=2; s.fps=30; s.fullscreen=false; s.mouseSensitivity=175; s.audioVolume=25; s.radioVolume=80; s.radioEnabled=false;
    std::ostringstream serial; city::writeSettings(serial,s);
    std::istringstream read(serial.str()); auto loaded=city::readSettings(read);
    assert(loaded.quality==2 && loaded.windowPreset==2 && loaded.fps==30 && !loaded.fullscreen && loaded.fpsCounter && loaded.mouseSensitivity==175 && loaded.audioVolume==25 && loaded.radioVolume==80 && !loaded.radioEnabled);
    std::istringstream badVolume("audio_volume=999\naudio_volume=-1\n");
    assert(city::readSettings(badVolume).audioVolume==75);
    city::lowSpec(loaded);
    assert(loaded.quality==0 && loaded.fps==30 && !loaded.fullscreen && loaded.fpsCounter);
    assert(loaded.audioVolume==25 && loaded.radioVolume==80 && !loaded.radioEnabled);
    assert((city::windowDimensions(loaded.windowPreset)==std::pair<int,int>{960,540}));
    assert(city::detailScale(0)<city::detailScale(1) && city::detailScale(1)<city::detailScale(2));
    auto rect=city::fitMap(640,480,549,412); assert(rect.w>0 && rect.h>0 && rect.x>=0 && rect.y>=0);
    assert(city::mapContains(rect,rect.x+rect.w/2,rect.y+rect.h/2));
    assert(!city::mapContains(rect,rect.x-1,rect.y));
    assert(city::courierReward(200)==380 && city::courierReward(500)>city::courierReward(200));
    assert(city::courierReward(100000)==900);
    std::set<std::string> existing{"GTA_Lipetsk_photo_001.png","GTA_Lipetsk_photo_002.png"};
    const auto exists=[&](const char* path){return existing.count(path)>0;};
    int counter=0;
    auto first=city::nextCaptureName(counter,"photo","png",exists);
    assert(first=="GTA_Lipetsk_photo_003.png");
    existing.insert(first);
    counter=0; // restart
    assert(city::nextCaptureName(counter,"photo","png",exists)=="GTA_Lipetsk_photo_004.png");
    return 0;
}
