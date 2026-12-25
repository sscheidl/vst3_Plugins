// Parameters of the Mendelejew plug-in and their mapping to engine values.
// Shared by the processor, the controller, the editor and the tests; free of
// VST3 types.
#pragma once

#include "controls.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace elements_synth {

// IDs are stored in automation data and in saved projects: never renumber.
// The first nineteen are the engine's controls, in the order of Control.
enum ParamId : std::uint32_t {
    kParamContour = 100,
    kParamBowLevel = 101,
    kParamBowTimbre = 102,
    kParamBlowLevel = 103,
    kParamBlowFlow = 104,
    kParamBlowTimbre = 105,
    kParamStrikeLevel = 106,
    kParamStrikeMallet = 107,
    kParamStrikeTimbre = 108,
    kParamCoarse = 109,
    kParamFine = 110,
    kParamGeometry = 111,
    kParamBrightness = 112,
    kParamDamping = 113,
    kParamPosition = 114,
    kParamSpace = 115,
    kParamFreeze = 116,
    kParamVelocity = 117,
    kParamVolume = 118,
    kParamPitchBend = 119, // fed by the MIDI pitch wheel; not saved
    kParamPolyphony = 120, // since 0.2.0: 1, 2, 4, 8 or 16 voices; set in the window, not automated
};
constexpr std::uint32_t kFirstParam = kParamContour;
constexpr int kParamCount = 21;

// The parameters a project stores, as indices (ID minus kFirstParam), in the
// order of the state file: all but the pitch wheel.
constexpr int kSavedParamCount = 20;
constexpr std::array<int, kSavedParamCount> kSavedIndex = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,
                                                           10, 11, 12, 13, 14, 15, 16, 17, 18, 20};
// The place of the number of voices among the saved values; a state of
// version 1 or 2 ends before it.
constexpr int kSavedPolyphony = 19;
constexpr int kStateV2Values = 19;

constexpr int Index(ParamId id) {
    return static_cast<int>(id) - static_cast<int>(kFirstParam);
}

static_assert(kSavedParamCount == static_cast<int>(kControlCount) + 1);
static_assert(Index(kParamVolume) == static_cast<int>(Control::Volume));
static_assert(Index(kParamCoarse) == static_cast<int>(Control::Coarse));
static_assert(Index(kParamFreeze) == static_cast<int>(Control::Freeze));

// MIDI controllers the host routes to parameters, on every channel. Where
// Torus Classic has a parameter of the same meaning, the number is the same.
constexpr int kMidiCcGeometry = 21;
constexpr int kMidiCcBrightness = 22;
constexpr int kMidiCcDamping = 23;
constexpr int kMidiCcPosition = 24;
constexpr int kMidiCcVolume = 33;
constexpr int kMidiCcSpace = 91; // "effects 1 depth", the usual reverb amount

constexpr double kDefaultPitchBend = 0.5; // wheel centred

// The number of voices: a list of five. One voice is the monophonic
// instrument as it was up to 0.1.5, and the default: older projects load
// with it.
constexpr int kPolyphonyChoices = 5;
constexpr int kPolyphonySteps = kPolyphonyChoices - 1; // the VST3 step count
constexpr int kPolyphonyVoices[kPolyphonyChoices] = {1, 2, 4, 8, 16};
constexpr double kDefaultPolyphony = 0.0; // one voice

// Which of the choices a normalized value stands for, and back.
inline int PolyphonyIndex(double normalized) {
    const int step = static_cast<int>(ControlClamp01(normalized) * (kPolyphonySteps + 1));
    return step < kPolyphonySteps ? step : kPolyphonySteps;
}

inline double PolyphonyNormalized(int index) {
    const int clamped = index < 0 ? 0 : (index > kPolyphonySteps ? kPolyphonySteps : index);
    return static_cast<double>(clamped) / kPolyphonySteps;
}

inline int PolyphonyVoices(double normalized) {
    return kPolyphonyVoices[PolyphonyIndex(normalized)];
}

inline double Clamp01(double value) {
    return ControlClamp01(value);
}

inline bool IsOn(double normalized) {
    return ControlIsOn(normalized);
}

// Since 0.1.4 a higher Damping means more damping, a shorter sound, as in
// Kekulé since its 0.2.0. The engine keeps the hardware's sense, where 1
// rings longest: the two are mirror images. Every other parameter is the
// engine's control value as it is.
constexpr int kDampingIndex = Index(kParamDamping);
static_assert(kDampingIndex == static_cast<int>(Control::Damping));

inline double EngineValue(int index, double normalized) {
    return index == kDampingIndex ? 1.0 - Clamp01(normalized) : Clamp01(normalized);
}

// The parameters' defaults: the engine's, Damping mirrored.
constexpr double kDefaults[kParamCount] = {
    kControlDefaults[0],  kControlDefaults[1],  kControlDefaults[2],  kControlDefaults[3],
    kControlDefaults[4],  kControlDefaults[5],  kControlDefaults[6],  kControlDefaults[7],
    kControlDefaults[8],  kControlDefaults[9],  kControlDefaults[10], kControlDefaults[11],
    kControlDefaults[12], 1.0 - kControlDefaults[13], kControlDefaults[14], kControlDefaults[15],
    kControlDefaults[16], kControlDefaults[17], kControlDefaults[18], kDefaultPitchBend,
    kDefaultPolyphony};

inline double DefaultOf(int index) {
    return index >= 0 && index < kParamCount ? kDefaults[index] : kDefaultPitchBend;
}

// The pitch wheel as MIDI has it: 14 bits, 8192 in the middle. The two halves
// differ by one step, so the centre is exactly 0 semitones.
constexpr int kPitchBendCentreRaw = 8192;
constexpr int kPitchBendMaxRaw = 16383;

inline int PitchBendRaw(double normalized) {
    return static_cast<int>(std::lround(Clamp01(normalized) * kPitchBendMaxRaw));
}

inline double PitchBendSemitones(double normalized) {
    const int raw = PitchBendRaw(normalized);
    return raw <= kPitchBendCentreRaw
               ? (raw - kPitchBendCentreRaw) * (kPitchBendRange / 8192.0)
               : (raw - kPitchBendCentreRaw) * (kPitchBendRange / 8191.0);
}

inline double PitchBendNormalized(double semitones) {
    if(!(semitones > -kPitchBendRange))
        return 0.0;
    if(semitones >= kPitchBendRange)
        return 1.0;
    const double raw = semitones <= 0.0
                           ? kPitchBendCentreRaw + semitones * (8192.0 / kPitchBendRange)
                           : kPitchBendCentreRaw + semitones * (8191.0 / kPitchBendRange);
    return Clamp01(std::round(raw) / kPitchBendMaxRaw);
}

// Layout of the saved state: the version, then the normalized values of the
// parameters 100..118 as doubles, in that order, then that of 120, the
// number of voices (version 3, 0.2.0). Version 2 (0.1.4) ends before it:
// such a state has one voice. Version 1 (0.1.0 to 0.1.3) also has Damping in
// the hardware's sense and is mirrored when it is read.
constexpr std::int32_t kStateVersion = 3;
constexpr std::int32_t kOldestStateVersion = 1;
// Controller state v2: version, zoom (double), keyboard shown (byte), keyboard
// transposition and panel (int32 each). Version 1 remains readable.
constexpr std::int32_t kControllerStateVersion = 2;

// The message that carries a key of the screen keyboard from the controller
// to the processor. Velocity 1..127 is a key going down, 0 its release.
constexpr const char* kNoteMessageId = "TaureonElementsNote";
constexpr const char* kNoteMessageNote = "note";
constexpr const char* kNoteMessageVelocity = "velocity";

// The message with which the processor tells the controller, on activation,
// at which rates it runs: for the status line of the window.
constexpr const char* kStatusMessageId = "TaureonElementsStatus";
constexpr const char* kStatusHostRate = "hostRate";     // float, Hz
constexpr const char* kStatusEngineRate = "engineRate"; // float, Hz
constexpr const char* kStatusLatency = "latency";       // int, host samples

} // namespace elements_synth
