#pragma once

#include <cmath>
#include <cstdint>

namespace taureon::herschel {

// IDs are stored in automation data and in saved projects: never renumber. The synth's
// own parameters will get IDs of their own in a later version.
enum ParamId : std::uint32_t {
    kParamAudioLevel = 100,
};

// Level of the audio that passes through, in dB. The lowest position is silence.
constexpr double kLevelMinDb = -60.0;
constexpr double kLevelMaxDb = 12.0;
constexpr double kDefaultLevel = -kLevelMinDb / (kLevelMaxDb - kLevelMinDb); // 0 dB

inline double Clamp01(double value) {
    return value >= 0.0 ? (value <= 1.0 ? value : 1.0) : 0.0; // NaN becomes 0
}

inline double LevelDb(double normalized) {
    return kLevelMinDb + Clamp01(normalized) * (kLevelMaxDb - kLevelMinDb);
}

inline double LevelNormalized(double db) {
    return Clamp01((db - kLevelMinDb) / (kLevelMaxDb - kLevelMinDb));
}

inline float LevelGain(double normalized) {
    if(!(normalized > 0.0))
        return 0.0f;
    return static_cast<float>(std::pow(10.0, LevelDb(normalized) / 20.0));
}

// The processor's state: version, level (double), channel (int32), device id and device
// name (each a length and UTF-8 bytes).
constexpr std::int32_t kStateVersion = 1;
// The controller's state: version, zoom (double), MIDI input and output with their names
// (texts), lower layer (int32), the shown object as SysEx (length and bytes).
constexpr std::int32_t kControllerStateVersion = 1;
constexpr std::int32_t kMaxStateText = 4096;
constexpr std::int32_t kMaxStateDump = 512 * 1024;

// Messages between controller and processor, all on the host's UI thread.
constexpr const char* kAudioSelectMessage = "TaureonHerschelAudioSelect"; // to the processor
constexpr const char* kAudioQueryMessage = "TaureonHerschelAudioQuery";   // to the processor
constexpr const char* kAudioStatusMessage = "TaureonHerschelAudioStatus"; // its answer
constexpr const char* kAttributeId = "id";
constexpr const char* kAttributeName = "name";
constexpr const char* kAttributeChannel = "channel";
constexpr const char* kAttributeState = "state";
constexpr const char* kAttributeText = "text";
constexpr const char* kAttributePeak = "peak";
constexpr const char* kAttributeGaps = "gaps";
constexpr const char* kAttributeLatency = "latency";

} // namespace taureon::herschel
