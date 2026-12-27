#include "../city_audio.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>

using city::audio::Mixer;
using city::audio::SoundState;
static double rms(const Mixer::Buffer& b) {
    double sum=0;
    for(short v:b) { assert(v >= -32112 && v <= 32112); sum+=double(v)*v; }
    return std::sqrt(sum/b.size());
}
int main() {
    Mixer mixer;
    Mixer::Buffer b{};
    mixer.setVolume(100);
    mixer.setState({});
    for(int i=0;i<4;i++) mixer.render(b);
    assert(rms(b)==0);
    SoundState state;
    state.active=true; state.inCar=true; state.speed=18.f; state.throttle=.6f;
    mixer.setState(state);
    for(int i=0;i<6;i++) mixer.render(b);
    const double engine=rms(b);
    assert(engine>500);
    mixer.setVolume(0);
    for(int i=0;i<12;i++) mixer.render(b);
    assert(rms(b)<1);
    mixer.setVolume(100);
    state.inCar=false; state.rain=1;
    mixer.setState(state);
    for(int i=0;i<20;i++) mixer.render(b);
    assert(rms(b)>100);
    Mixer footsteps;
    footsteps.setVolume(100);
    state.rain=0; state.movingOnGround=true;
    footsteps.setState(state);
    double maxStep=0;
    for(int i=0;i<35;i++) { footsteps.render(b); maxStep=std::max(maxStep,rms(b)); }
    assert(maxStep>250);
    Mixer ui; ui.setVolume(100); ui.click(); ui.render(b); assert(rms(b)>10);
}
