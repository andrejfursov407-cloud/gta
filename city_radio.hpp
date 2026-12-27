#pragma once
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <system_error>
#include <vector>

namespace city::radio {
namespace fs = std::filesystem;

// Resolve the executable directory even when launched from another location.
// On Windows the implementation uses the wide-character executable path.
fs::path applicationDirectory(const char* fallback);

inline bool isMp3(const fs::path& path) {
    auto ext=path.extension().u8string();
    for(char& c:ext) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    return ext==".mp3";
}
inline std::vector<fs::path> discover(const fs::path& dir) {
    std::vector<fs::path> result;
    std::error_code ec;
    fs::directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec), end;
    while(!ec && it!=end) {
        std::error_code statusError;
        // Don't follow links or recurse into unrelated directories.
        if(fs::is_regular_file(it->symlink_status(statusError)) && !statusError && isMp3(it->path()))
            result.push_back(it->path());
        it.increment(ec);
    }
    std::sort(result.begin(),result.end());
    return result;
}
inline std::size_t nextIndex(std::size_t index,std::size_t count,int direction) {
    if(!count) return 0;
    index%=count;
    return direction<0 ? (index==0?count-1:index-1) : (index+1)%count;
}

class Radio {
public:
    Radio()=default;
    Radio(const Radio&)=delete;
    Radio& operator=(const Radio&)=delete;
    static constexpr std::uintmax_t maxTrackBytes=64u*1024u*1024u;

    void init(fs::path dir,bool audioReady,int volume=60,bool enabled=true) {
        shutdown();
        directory_=std::move(dir);
        audioReady_=audioReady;
        enabled_=enabled;
        volume_=std::clamp(volume,0,100);
        std::error_code ec;
        fs::create_directories(directory_,ec);
        refresh();
    }
    void shutdown() {
        unload();
        audioReady_=false;
        tracks_.clear();
        index_=0;
        wasInCar_=false;
        needsStart_=true;
        invalid_=false;
        attempted_=0;
    }

    bool enabled() const { return enabled_; }
    int volume() const { return volume_; }
    std::size_t count() const { return tracks_.size(); }
    std::size_t number() const { return loaded_ ? index_+1 : 0; }
    bool ready() const { return audioReady_; }
    bool failed() const { return invalid_; }
    bool loaded() const { return loaded_; }
    float position() const { return position_; }
    float duration() const { return duration_; }
    std::string title() const {
        if(!loaded_ || index_>=tracks_.size()) return {};
        auto name=tracks_[index_].stem().u8string();
        for(char& c:name) if(static_cast<unsigned char>(c)<32 || c==127) c=' ';
        return name;
    }

    void setVolume(int volume) { volume_=std::clamp(volume,0,100); }
    void toggle() {
        enabled_=!enabled_;
        if(enabled_) refresh();
        else pause();
    }

    // Selecting another track enables the radio. A fresh scan picks up files
    // dropped into radio/ while the game is running.
    void step(int direction) {
        enabled_=true;
        const bool hadTrack=loaded_;
        refresh();
        if(hadTrack && loaded_) index_=nextIndex(index_,tracks_.size(),direction);
        else if(!tracks_.empty() && direction<0) index_=tracks_.size()-1;
        unload();
        startDirection_=direction<0?-1:1;
        needsStart_=true;
        invalid_=false;
        attempted_=0;
    }

    // This must run once per game frame; decoding is streamed on the existing
    // raylib audio device, not played as a whole uncompressed Sound.
    void update(bool inCar,bool allowPlayback,int masterVolume,float dt) {
        if(inCar && !wasInCar_) refresh();
        wasInCar_=inCar;
        if(!audioReady_ || !enabled_ || !inCar || !allowPlayback) { pause(); return; }
        if(!loaded_ && needsStart_) openTrack(startDirection_);
        if(!loaded_) return;

        // Leave headroom for the engine and ambient effects. F7/F8 apply
        // globally while F9 is an independent radio volume.
        SetMusicVolume(music_,.65f*volume_/100.f*std::clamp(masterVolume,0,100)/100.f);
        if(!playing_) {
            if(started_) ResumeMusicStream(music_);
            else { PlayMusicStream(music_); started_=true; }
            playing_=true;
        }

        UpdateMusicStream(music_);
        const float now=GetMusicTimePlayed(music_);
        elapsed_+=std::clamp(dt,0.f,.25f);
        // Keep raylib's decoder looping to prevent its non-looping mode from
        // stopping as soon as the final buffer is queued (before it is heard).
        // Then advance at an actual playback cursor wrap, not on buffer fill.
        const bool wrapped=elapsed_>=duration_*.70f &&
            position_>duration_*.65f && now<duration_*.35f;
        const bool ended=!IsMusicStreamPlaying(music_);
        // The small time-margin fallback also covers very short files and
        // extreme frame stalls where a complete wrap could occur between ticks.
        position_=now;
        if(tracks_.size()>1 && (wrapped || ended || elapsed_>duration_+.5f)) {
            index_=nextIndex(index_,tracks_.size(),1);
            unload();
            startDirection_=1;
            needsStart_=true;
            attempted_=0;
        }
    }

private:
    // The compressed bytes of a single MP3 are read with std::filesystem's
    // native (wide on Windows) path, avoiding narrow filename decoder issues.
    // The decoder streams PCM and retains this buffer until UnloadMusicStream.
    bool load(const fs::path& path) {
        std::error_code ec;
        const auto size=fs::file_size(path,ec);
        if(ec || !size || size>maxTrackBytes) return false;
        try {
            compressed_.resize(static_cast<std::size_t>(size));
        } catch(const std::bad_alloc&) { releaseBytes(); return false; }
        std::ifstream input(path,std::ios::binary);
        if(!input.read(reinterpret_cast<char*>(compressed_.data()),static_cast<std::streamsize>(size))) {
            releaseBytes();
            return false;
        }
        // A larger music buffer tolerates 30 FPS and occasional slow frames
        // on old systems. Restore the game's existing 1024-frame SFX default.
        SetAudioStreamBufferSizeDefault(4096);
        music_=LoadMusicStreamFromMemory(".mp3",compressed_.data(),static_cast<int>(compressed_.size()));
        SetAudioStreamBufferSizeDefault(1024);
        if(!IsMusicValid(music_) || !IsAudioStreamValid(music_.stream)) {
            if(music_.ctxData || music_.stream.buffer) UnloadMusicStream(music_);
            music_={};
            releaseBytes();
            return false;
        }
        duration_=GetMusicTimeLength(music_);
        if(!std::isfinite(duration_) || duration_<.05f) {
            UnloadMusicStream(music_); music_={}; releaseBytes(); duration_=0;
            return false;
        }
        music_.looping=true;
        loaded_=true;
        return true;
    }

    void releaseBytes() { std::vector<unsigned char>().swap(compressed_); }
    void pause() {
        if(loaded_ && playing_) { PauseMusicStream(music_); playing_=false; }
    }
    void unload() {
        if(loaded_) { UnloadMusicStream(music_); music_={}; }
        loaded_=false; playing_=false; started_=false;
        elapsed_=position_=duration_=0;
        releaseBytes();
    }
    void refresh() {
        fs::path previous;
        if(loaded_ && index_<tracks_.size()) previous=tracks_[index_];
        auto found=discover(directory_);
        if(loaded_) {
            auto match=std::find(found.begin(),found.end(),previous);
            if(match==found.end()) { unload(); index_=0; }
            else index_=static_cast<std::size_t>(match-found.begin());
        } else index_=found.empty()?0:std::min(index_,found.size()-1);
        tracks_=std::move(found);
        if(!loaded_) { needsStart_=true; invalid_=false; attempted_=0; }
    }
    void openTrack(int direction) {
        if(tracks_.empty()) { needsStart_=false; return; }
        // Try at most two files per frame: a folder full of damaged tracks
        // must not stall rendering. Stop after one bounded pass through it.
        for(int frameTry=0;frameTry<2 && attempted_<tracks_.size();++frameTry) {
            ++attempted_;
            if(load(tracks_[index_])) {
                needsStart_=false; invalid_=false; attempted_=0;
                return;
            }
            index_=nextIndex(index_,tracks_.size(),direction);
        }
        if(attempted_>=tracks_.size()) { needsStart_=false; invalid_=true; }
    }

    fs::path directory_;
    std::vector<fs::path> tracks_;
    std::vector<unsigned char> compressed_;
    Music music_{};
    std::size_t index_=0, attempted_=0;
    bool audioReady_=false, enabled_=true, loaded_=false, started_=false, playing_=false;
    bool needsStart_=true, invalid_=false, wasInCar_=false;
    int startDirection_=1, volume_=60;
    float position_=0, duration_=0, elapsed_=0;
};
} // namespace city::radio
