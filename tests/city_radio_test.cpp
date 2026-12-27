#include "../city_radio.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

int main(int argc,char** argv) {
    namespace fs=std::filesystem;
    using namespace city::radio;

    // Normal CTest is filesystem-only and needs no sound or display device.
    const auto suffix=std::chrono::steady_clock::now().time_since_epoch().count();
    auto root=fs::temp_directory_path()/("gta-radio-test-"+std::to_string(suffix));
    auto cleanup=[&](){std::error_code ec;fs::remove_all(root,ec);};
    fs::create_directories(root/"radio"/"nested");
    std::ofstream(root/"radio"/"01.mp3").put('x');
    std::ofstream(root/"radio"/fs::u8path(u8"02-трек.MP3")).put('x');
    std::ofstream(root/"radio"/"03.Mp3").put('x');
    std::ofstream(root/"radio"/"ignore.wav").put('x');
    std::ofstream(root/"radio"/"nested"/"not-in-list.mp3").put('x');
    fs::create_directories(root/"radio"/"folder.mp3");
    auto tracks=discover(root/"radio");
    assert(tracks.size()==3);
    assert(tracks[0].filename()=="01.mp3");
    assert(tracks[1].filename()==fs::u8path(u8"02-трек.MP3"));
    assert(tracks[2].filename()=="03.Mp3");
    assert(discover(root/"missing").empty());
    assert(nextIndex(2,3,1)==0 && nextIndex(0,3,-1)==2 && nextIndex(0,0,-1)==0);
    {
        Radio radio;
        radio.init(root/"empty",false);
        assert(fs::is_directory(root/"empty") && radio.count()==0 && radio.enabled());
        radio.update(true,true,75,.016f);
        assert(!radio.loaded());
        radio.init(root/"radio",false,65,false);
        assert(!radio.ready() && !radio.enabled() && radio.count()==3 && radio.volume()==65);
        radio.toggle();
        radio.step(1);
        radio.update(true,true,75,.016f);
        assert(radio.enabled() && !radio.loaded());
        radio.setVolume(500);
        assert(radio.volume()==100);
        radio.shutdown();
    }
    cleanup();

    // Optional real-decoder integration run: pass a folder with 00-bad.mp3
    // (bad data) and two short non-musical fixtures 01-*.mp3, 02-*.mp3.
    // These are generated in a temporary directory, never committed.
    if(argc>1) {
        InitAudioDevice();
        if(!IsAudioDeviceReady()) { std::cout<<"Audio device unavailable\n"; return 77; }
        Radio radio;
        radio.init(fs::path(argv[1]),true,0,true);
        assert(radio.count()==3);
        radio.update(true,true,100,.016f);
        assert(radio.loaded() && radio.number()==2 && radio.duration()>.1f);
        const std::string first=radio.title();
        assert(!first.empty());
        auto tick=[&](float seconds) {
            for(int i=0;i<static_cast<int>(seconds*60);++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(17));
                radio.update(true,true,100,1.f/60.f);
            }
        };
        tick(.15f);
        auto before=radio.position();
        assert(before>=0.f);
        radio.update(false,false,100,.016f);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        radio.update(false,false,100,.016f);
        assert(radio.position()==before);
        radio.update(true,true,100,.016f);
        assert(radio.title()==first);
        radio.step(1);
        radio.update(true,true,100,.016f);
        assert(radio.loaded() && radio.number()==3 && radio.title()!=first);
        radio.step(-1);
        radio.update(true,true,100,.016f);
        assert(radio.loaded() && radio.number()==2);
        // Verify the actual decoder progresses and switches tracks on end.
        bool advanced=false;
        for(int i=0;i<240 && !advanced;++i) {
            tick(1.f/60.f);
            advanced=radio.loaded() && radio.number()==3;
        }
        assert(advanced);
        radio.toggle(); assert(!radio.enabled());
        radio.update(true,true,100,.016f);
        radio.shutdown();
        CloseAudioDevice();
    }
    return 0;
}
