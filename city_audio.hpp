#pragma once
#include "raylib.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace city::audio {

// One mono PCM stream. All sounds are original synthesis: no sound files,
// downloads, network access, licensed music, or extra dependency.
struct SoundState {
    bool active = false;
    bool inCar = false;
    bool engineRunning = true;
    bool movingOnGround = false;
    bool running = false;
    float speed = 0.f;            // metres/second
    float throttle = 0.f;         // 0..1
    float nearbyTraffic = 0.f;    // 0..1
    float rain = 0.f;             // 0..1
};

class Mixer {
public:
    static constexpr int sampleRate = 24000;
    static constexpr int framesPerBuffer = 1024;
    using Buffer = std::array<std::int16_t, framesPerBuffer>;

    void setVolume(int percent) { volumeTarget_ = std::clamp(percent, 0, 100)*.01f; }
    void setState(SoundState state) { state_ = state; }
    void click() { clickEnv_ = 1.f; }

    void render(Buffer& samples) {
        constexpr float pi2=6.28318530718f;
        const float car = state_.active && state_.inCar ? 1.f : 0.f;
        const float engine = car && state_.engineRunning ? 1.f : 0.f;
        const float speed = std::clamp(std::fabs(state_.speed)/35.f,0.f,1.f);
        const float thr = std::clamp(state_.throttle,0.f,1.f);
        const float rain = state_.active ? std::clamp(state_.rain,0.f,1.f)*(state_.inCar?.48f:1.f):0.f;
        const float traffic=state_.active?std::clamp(state_.nearbyTraffic,0.f,1.f):0.f;
        const float city=state_.active?1.f:0.f;
        // A series of gear-like RPM ranges avoids a single monotonous tone.
        const float v = std::fabs(state_.speed);
        const float rev = v<8.f ? v/8.f : v<16.f ? (v-8.f)/8.f : v<26.f ? (v-16.f)/10.f : std::clamp((v-26.f)/17.f,0.f,1.f);
        const float frequency = 33.f + 45.f*rev + 23.f*thr;
        const float stepRate = state_.active && !state_.inCar && state_.movingOnGround ? (state_.running?3.5f:2.1f):0.f;
        for(auto& output:samples) {
            // Ramp all continuously varying signals, including volume and
            // engine pitch, to prevent clicks when changing game state.
            volume_ += (volumeTarget_-volume_)*.0019f;
            carGain_ += (car-carGain_)*.0008f;
            engineGain_ += (engine-engineGain_)*.0008f;
            engineHz_ += (frequency-engineHz_)*.0007f;
            engineLoad_ += (thr-engineLoad_)*.0009f;
            roadGain_ += (speed-roadGain_)*.0013f;
            cityGain_ += (city-cityGain_)*.0005f;
            rainGain_ += (rain-rainGain_)*.001f;
            trafficGain_ += (traffic-trafficGain_)*.0007f;

            const float n=noise();
            lowNoise_ += (n-lowNoise_)*.020f;
            midNoise_ += (n-midNoise_)*.18f;
            slowNoise_ += (n-slowNoise_)*.0011f;
            const float high=n-midNoise_;

            enginePhase_ += engineHz_/sampleRate;
            if(enginePhase_>=1.f) enginePhase_-=1.f;
            const float angle=pi2*enginePhase_;
            const float engineWave=.62f*std::sin(angle)+.23f*std::sin(2.f*angle)+.10f*std::sin(3.f*angle)+.05f*std::sin(4.f*angle);
            const float motor = engineGain_*((.10f+.13f*engineLoad_)*engineWave+.035f*midNoise_);
            const float tires = carGain_*roadGain_*(.028f*high+.075f*lowNoise_);
            // Filtered uninterrupted noise beds, not tonal music.
            const float ambience=cityGain_*(.055f*slowNoise_+.025f*lowNoise_)+trafficGain_*(.2f*slowNoise_+.12f*lowNoise_);
            const float rainfall=rainGain_*(.10f*high+.06f*midNoise_);

            if(stepRate>0.f) {
                stepPhase_+=stepRate/sampleRate;
                if(stepPhase_>=1.f) { stepPhase_-=1.f; stepEnv_=1.f; }
            } else {
                // Begin walking with a prompt footfall rather than waiting
                // for a full cycle, while allowing the previous impact to fade.
                stepPhase_=.94f;
            }
            stepEnv_*=.9991f;
            clickEnv_*=.995f;
            const float foot=stepEnv_*(.21f*midNoise_+.09f*lowNoise_);
            const float ui=clickEnv_*(.12f*high+.09f*midNoise_);
            const float signal=(motor+tires+ambience+rainfall+foot+ui)*volume_;
            output=static_cast<std::int16_t>(std::clamp(signal,-.98f,.98f)*32767.f);
        }
    }

private:
    SoundState state_{};
    std::uint32_t rng_=0x681b28adu;
    float noise() {
        rng_^=rng_<<13; rng_^=rng_>>17; rng_^=rng_<<5;
        return static_cast<float>(rng_&0xffffu)/32767.5f-1.f;
    }
    float volume_=0.f, volumeTarget_=.75f, carGain_=0.f, engineGain_=0.f, engineHz_=33.f, engineLoad_=0.f,
          roadGain_=0.f, cityGain_=0.f, rainGain_=0.f, trafficGain_=0.f;
    float lowNoise_=0.f, midNoise_=0.f, slowNoise_=0.f, enginePhase_=0.f,
          stepPhase_=.94f, stepEnv_=0.f, clickEnv_=0.f;
};

class CityAudio {
public:
    CityAudio() = default;
    CityAudio(const CityAudio&)=delete;
    CityAudio& operator=(const CityAudio&)=delete;

    void init(int volume) {
        if (ready_) return;
        mixer_.setVolume(volume);
        InitAudioDevice();
        if (!IsAudioDeviceReady()) return;
        deviceOpened_=true;
        SetAudioStreamBufferSizeDefault(Mixer::framesPerBuffer);
        stream_=LoadAudioStream(Mixer::sampleRate,16,1);
        if (!IsAudioStreamValid(stream_)) { shutdown(); return; }
        ready_=true;
        // Prefill with quiet samples so starting playback is click-free.
        Mixer::Buffer silent{};
        for(int i=0;i<2 && IsAudioStreamProcessed(stream_);++i)
            UpdateAudioStream(stream_,silent.data(),Mixer::framesPerBuffer);
        PlayAudioStream(stream_);
    }

    bool ready() const { return ready_; }
    void setVolume(int volume) { mixer_.setVolume(volume); }
    void click() { if(ready_) mixer_.click(); }
    void update(const SoundState& state) {
        if(!ready_) return;
        mixer_.setState(state);
        // The audio thread owns playback; feed each processed half-buffer
        // from the game thread, capped at two updates per frame.
        for(int i=0;i<2 && IsAudioStreamProcessed(stream_);++i) {
            mixer_.render(buffer_);
            UpdateAudioStream(stream_,buffer_.data(),Mixer::framesPerBuffer);
        }
    }

    void shutdown() {
        if (ready_) { StopAudioStream(stream_); UnloadAudioStream(stream_); ready_=false; }
        if (deviceOpened_) { CloseAudioDevice(); deviceOpened_=false; }
    }

private:
    AudioStream stream_{};
    Mixer mixer_{};
    Mixer::Buffer buffer_{};
    bool deviceOpened_=false;
    bool ready_=false;
};
} // namespace city::audio
