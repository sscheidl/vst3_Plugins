#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace eurorack_pilot {

// The rack runs on Mendelejew's fixed-rate clock. The host can run at a
// different rate. The streaming adapter translates the audio and event time.
inline constexpr double kRate = 48000.0;
inline constexpr int kQuantum = 24;

enum Control { Tune, Timbre, Decay, Output, FxMix, ModDepth, Generate, CommonCount };
inline constexpr int kEngineSlots = 8;
inline constexpr int kFxSlots = 4;
inline constexpr int kEngineFirst = CommonCount;
inline constexpr int kFxFirst = kEngineFirst + kEngineSlots;
inline constexpr int Count = kFxFirst + kFxSlots;
inline constexpr std::array<const char*, CommonCount> kNames{
    "Tune", "Timbre", "Decay", "Output", "FX Mix", "MOD Depth", "GEN"
};
using Values = std::array<float, Count>;
inline constexpr Values kDefaults{0.5f, 0.5f, 0.65f, 0.7f, 0, 0, 0};

struct Parameter {
    const char* name = nullptr;
    float initial = 0;
};

const std::array<Parameter, kEngineSlots>& EngineParameters();
const std::array<Parameter, kFxSlots>& EffectParameters();

inline Parameter ParameterAt(int index) {
    if(index < CommonCount)
        return {kNames[index], kDefaults[index]};
    if(index < kFxFirst)
        return EngineParameters()[index - kEngineFirst];
    return EffectParameters()[index - kFxFirst];
}

inline Values Defaults() {
    Values values{};
    for(int index = 0; index < Count; ++index)
        values[index] = ParameterAt(index).initial;
    return values;
}

struct Tone {
    float semitones;
    float timbre;
    float decay;
    std::span<const float, kEngineSlots> parameters;
};

struct Note {
    std::uint32_t key;
    int pitch;
    int velocity;
};

using AudioBlock = std::span<float, kQuantum>;

// Preparation may allocate. Reset, note dispatch and render run on the audio
// thread and must not allocate, lock, do I/O or throw.
class Voice {
public:
    virtual ~Voice() = default;
    virtual bool Prepare() = 0;
    virtual void Reset() = 0;
    virtual void Strike(int pitch, int velocity) = 0;
    virtual void Release() = 0;
    virtual void Render(const Tone& tone, AudioBlock left, AudioBlock right) = 0;
};

class Effect {
public:
    virtual ~Effect() = default;
    virtual void Reset() = 0;
    virtual void Render(AudioBlock left, AudioBlock right, float mix,
                        std::span<const float, kFxSlots> parameters) = 0;
};

// Implement each factory in an independent translation unit. CMake selects
// the implementations when a developer configures the pilot.
std::unique_ptr<Voice> MakeVoice();
std::unique_ptr<Effect> MakeEffect();

} // namespace eurorack_pilot
