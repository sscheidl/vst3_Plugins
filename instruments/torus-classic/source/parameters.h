// Parameters of Torus Classic and their mapping to engine values. Shared by
// the processor, the controller, the editor and the tests; free of VST3 types.
#pragma once

#include "modulation.h"
#include "output_stage.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace torus_classic {

// IDs are stored in automation data and in saved projects: never renumber.
enum ParamId : std::uint32_t {
    kParamTune = 100,
    kParamStructure = 101,
    kParamBrightness = 102,
    kParamDamping = 103,
    kParamPosition = 104,
    kParamExcitation = 105,
    kParamModel = 106,
    kParamVolume = 107,
    kParamPitchBend = 108, // fed by the MIDI pitch wheel; not saved
    kParamFilter = 109,    // since 0.2.0: low-pass over the whole output
    kParamTuneFree = 110,  // since 0.2.0: off = Tune in semitones
    kParamPolyphony = 111, // since 0.3.0: 4, 8 or 16 voices; set in the window, not automated
    // Since 0.4.0: the modulation. 112..135 are its settings in the order of
    // ModSetting (modulation.h); 136..145 the inputs of the five knobs that
    // can be modulated, in the order of ModTarget, source then depth.
    kParamModFirst = 112,
    kParamModWheel = 146,   // fed by MIDI controller 1; not saved
    kParamAftertouch = 147, // fed by channel pressure; not saved
    // 148..152, read only: what a modulated knob currently sounds like, for
    // the window. Written by the processor; see kMeterCount below.
    kParamMeterFirst = 148,
};
constexpr std::uint32_t kFirstParam = kParamTune;
// The parameters the processor takes: everything but the meters.
constexpr int kParamCount = 48;

// The knobs the modulation can move, in the order of their inputs.
enum ModTarget : int {
    kModTargetTune,
    kModTargetStructure,
    kModTargetBrightness,
    kModTargetDamping,
    kModTargetPosition,
    kModTargetCount,
};
constexpr ParamId kModTargetParam[kModTargetCount] = {kParamTune, kParamStructure, kParamBrightness,
                                                      kParamDamping, kParamPosition};
constexpr const char* kModTargetNames[kModTargetCount] = {"Tune", "Structure", "Brightness",
                                                          "Damping", "Position"};
// The modulation's parameters: its fixed settings and the targets' inputs.
constexpr int kModParamCount = kModFixedSettings + 2 * kModTargetCount;
constexpr int kMeterCount = kModTargetCount;
// All the controller declares.
constexpr int kControllerParamCount = kParamCount + kMeterCount;
// Tune at a depth of 100 %: this many semitones up and down.
constexpr double kModTuneRange = 12.0;

constexpr int Index(ParamId id) {
    return static_cast<int>(id) - static_cast<int>(kFirstParam);
}

// The parameter of a modulation setting, and the setting of a parameter.
constexpr ParamId ModParam(unsigned setting) {
    return static_cast<ParamId>(kParamModFirst + setting);
}
constexpr bool IsModParam(std::uint32_t id) {
    return id >= kParamModFirst && id < kParamModFirst + kModParamCount;
}
constexpr unsigned ModSettingOf(std::uint32_t id) {
    return id - kParamModFirst;
}
constexpr ParamId ModSourceParam(int target) {
    return ModParam(ModTargetSource(target));
}
constexpr ParamId ModDepthParam(int target) {
    return ModParam(ModTargetDepth(target));
}
constexpr ParamId MeterParam(int target) {
    return static_cast<ParamId>(kParamMeterFirst + static_cast<std::uint32_t>(target));
}

// The parameters a project stores, as indices (ID minus kFirstParam), in the
// order of the state file: all but the pitch wheel, the mod wheel and the
// aftertouch.
constexpr int kSavedParamCount = 45;
constexpr std::array<int, kSavedParamCount> kSavedIndex = [] {
    std::array<int, kSavedParamCount> index{};
    int count = 0;
    for(int i = 0; i < kParamCount; ++i)
        if(i != Index(kParamPitchBend) && i != Index(kParamModWheel) && i != Index(kParamAftertouch))
            index[static_cast<std::size_t>(count++)] = i;
    return index;
}();
// Where the parameters added since 0.2.0 sit in that order.
constexpr int kSavedFilter = 8;
constexpr int kSavedTuneFree = 9;
constexpr int kSavedPolyphony = 10;
constexpr int kSavedModFirst = 11; // the modulation's, kModParamCount of them

// MIDI controllers the host routes to the parameters, on every channel: the
// numbers of the Daisy firmware, plus 74 (the usual "brightness" controller)
// for the filter. The firmware's reverb controllers 26, 27, 30, 31, 32 and
// its polyphony controller 29 have no counterpart here: the number of voices
// is chosen in the window and has no controller.
constexpr int kMidiCcTune = 20;
constexpr int kMidiCcStructure = 21;
constexpr int kMidiCcBrightness = 22;
constexpr int kMidiCcDamping = 23;
constexpr int kMidiCcPosition = 24;
constexpr int kMidiCcExcitation = 25;
constexpr int kMidiCcModel = 28;
constexpr int kMidiCcVolume = 33;
constexpr int kMidiCcFilter = 74;

constexpr double kTuneRange = 24.0;      // semitones up and down
constexpr double kPitchBendRange = 2.0;  // semitones up and down
constexpr int kModelCount = 6;
constexpr int kModelSteps = kModelCount - 1; // the VST3 step count

// The number of voices: banks of four, see engine/synth.h. A list of three
// choices today; a fourth (32) would need another bank count in the engine,
// another entry here and a new state version, nothing else.
constexpr int kPolyphonyChoices = 3;
constexpr int kPolyphonySteps = kPolyphonyChoices - 1; // the VST3 step count
constexpr int kPolyphonyVoices[kPolyphonyChoices] = {4, 8, 16};

// In the order of torus::ResonatorModel. The last one is the dry synthesis
// branch of the firmware's "String & Reverb"; here it has no reverb, hence
// the name.
constexpr const char* kModelNames[kModelCount] = {
    "Modal Resonator", "Sympathetic Strings", "Inharmonic Strings",
    "FM Voice",        "Western Chords",      "Stereo Strings"};

// Defaults as normalized values (0..1).
constexpr double kDefaultTune = 0.5; // 0 semitones
constexpr double kDefaultStructure = 0.5;
constexpr double kDefaultBrightness = 0.5;
constexpr double kDefaultDamping = 0.5;
constexpr double kDefaultPosition = 0.5;
constexpr double kDefaultExcitation = 0.8;
constexpr double kDefaultModel = 0.0;     // Modal Resonator
constexpr double kDefaultVolume = 1.0;    // 100 %: the firmware's level
constexpr double kDefaultPitchBend = 0.5; // wheel centred
constexpr double kDefaultFilter = 1.0;    // open: the filter does nothing
constexpr double kDefaultTuneFree = 0.0;  // Tune moves in semitones
constexpr double kDefaultPolyphony = 0.0; // four voices, as up to 0.2.x

constexpr double kDefaultModWheel = 0.0;
constexpr double kDefaultAftertouch = 0.0;

// By index; the modulation's settings bring their own (modulation.h).
constexpr std::array<double, kParamCount> kDefaults = [] {
    std::array<double, kParamCount> defaults{
        kDefaultTune,      kDefaultStructure,  kDefaultBrightness, kDefaultDamping,
        kDefaultPosition,  kDefaultExcitation, kDefaultModel,      kDefaultVolume,
        kDefaultPitchBend, kDefaultFilter,     kDefaultTuneFree,   kDefaultPolyphony};
    for(int setting = 0; setting < kModParamCount; ++setting)
        defaults[static_cast<std::size_t>(Index(ModParam(static_cast<unsigned>(setting))))] =
            ModSettingDefault(static_cast<unsigned>(setting));
    defaults[static_cast<std::size_t>(Index(kParamModWheel))] = kDefaultModWheel;
    defaults[static_cast<std::size_t>(Index(kParamAftertouch))] = kDefaultAftertouch;
    return defaults;
}();

inline double Clamp01(double value) {
    return value >= 0.0 ? (value <= 1.0 ? value : 1.0) : 0.0; // NaN becomes 0
}

// A value for a parameter as the instrument keeps it. The mixer cannot
// listen to itself, but its two source lists have the numbers of all the
// others, so a host can pick MIX there: that is no source.
inline double AcceptedValue(std::uint32_t id, double normalized) {
    if((id == ModParam(kModMixASource) || id == ModParam(kModMixBSource))
       && ModStepIndex(normalized, kModSourceCount - 1) == static_cast<int>(ModSource::Mix))
        return 0.0;
    return normalized;
}

// The model a normalized value stands for, by the rule VST3 defines for
// stepped parameters. Hosts, the parameter's display, its text input and the
// engine all use this one function.
inline int ModelIndex(double normalized) {
    const int step = static_cast<int>(Clamp01(normalized) * (kModelSteps + 1));
    return step < kModelSteps ? step : kModelSteps;
}

inline double ModelNormalized(int index) {
    const int clamped = index < 0 ? 0 : (index > kModelSteps ? kModelSteps : index);
    return static_cast<double>(clamped) / kModelSteps;
}

// The same for the number of voices: which of the choices a value stands for.
inline int PolyphonyIndex(double normalized) {
    const int step = static_cast<int>(Clamp01(normalized) * (kPolyphonySteps + 1));
    return step < kPolyphonySteps ? step : kPolyphonySteps;
}

inline double PolyphonyNormalized(int index) {
    const int clamped = index < 0 ? 0 : (index > kPolyphonySteps ? kPolyphonySteps : index);
    return static_cast<double>(clamped) / kPolyphonySteps;
}

inline int PolyphonyVoices(double normalized) {
    return kPolyphonyVoices[PolyphonyIndex(normalized)];
}

// A switch as a normalized value: on from the middle up (VST3 step rule).
inline bool IsOn(double normalized) {
    return Clamp01(normalized) >= 0.5;
}

inline double TuneSemitones(double normalized) {
    return (2.0 * Clamp01(normalized) - 1.0) * kTuneRange;
}

inline double TuneNormalized(double semitones) {
    return Clamp01((semitones / kTuneRange + 1.0) * 0.5);
}

// The whole semitone nearest to a normalized Tune, -24..24. The one place
// that decides it: the display, the text input and the engine all round
// here, from the host's double value, so they cannot fall on different
// sides of a half semitone.
inline int TuneStep(double normalized) {
    return static_cast<int>(std::lround(TuneSemitones(normalized)));
}

// Tune as it sounds: the nearest whole semitone, unless free tuning is on.
inline double TuneSounding(double normalized, bool free) {
    return free ? Clamp01(normalized) : TuneNormalized(TuneStep(normalized));
}

// Since 0.2.0 a higher Damping means more damping, a shorter sound. The
// engine keeps Rings' sense, where 1 sustains: the two are mirror images.
inline double EngineDamping(double normalized) {
    return 1.0 - Clamp01(normalized);
}

// The low-pass over the output: 100 Hz at 0, 20 kHz at kFilterTop and above.
// Between kFilterTop and 1 the filtered signal gives way to the unfiltered
// one, so that fully open means untouched.
constexpr double kFilterLowHz = OutputStage::kLowHz;
constexpr double kFilterHighHz = OutputStage::kHighHz;
constexpr double kFilterTop = OutputStage::kTop;

inline double FilterHz(double normalized) {
    const double position = Clamp01(normalized) / kFilterTop;
    return kFilterLowHz * std::pow(kFilterHighHz / kFilterLowHz, position < 1.0 ? position : 1.0);
}

inline double FilterNormalized(double hz) {
    if(!(hz > kFilterLowHz))
        return 0.0;
    if(hz >= kFilterHighHz)
        return kFilterTop;
    return kFilterTop * std::log(hz / kFilterLowHz) / std::log(kFilterHighHz / kFilterLowHz);
}

// The pitch wheel as the firmware knows it: 14 bits, 8192 in the middle.
constexpr int kPitchBendCentreRaw = 8192;
constexpr int kPitchBendMaxRaw = 16383;

inline int PitchBendRaw(double normalized) {
    return static_cast<int>(std::lround(Clamp01(normalized) * kPitchBendMaxRaw));
}

// The firmware's bend curve (config.h, Bend): -2 at 0, 0 at 8192, +2 at 16383.
// The two halves differ by one step, so the centre is exactly 0.
inline double PitchBendSemitones(double normalized) {
    const int raw = PitchBendRaw(normalized);
    return raw <= kPitchBendCentreRaw
               ? (raw - kPitchBendCentreRaw) / 4096.0
               : (raw - kPitchBendCentreRaw) * (kPitchBendRange / 8191.0);
}

inline double PitchBendNormalized(double semitones) {
    if(!(semitones > -kPitchBendRange))
        return 0.0;
    if(semitones >= kPitchBendRange)
        return 1.0;
    const double raw = semitones <= 0.0
                           ? kPitchBendCentreRaw + semitones * 4096.0
                           : kPitchBendCentreRaw + semitones * (8191.0 / kPitchBendRange);
    return Clamp01(std::round(raw) / kPitchBendMaxRaw);
}

// Layout of the saved state.
//   Version 4 (since 0.4.0): the normalized values of the parameters
//     100..107, 109, 110, 111 and 112..145 as doubles, in that order.
//   Version 3 (0.3.x): without the modulation (112..145); such a state has
//     no input with a source, every depth at none: it sounds as it did.
//   Version 2 (0.2.x): also without 111; such a state has four voices.
//   Version 1 (0.1.x): the parameters 100..107 only. Damping had Rings'
//     sense then (1 sustained) and Tune was always free; a version 1 state
//     is converted when read, so an old project sounds as it did.
constexpr std::int32_t kStateVersion = 4;
constexpr std::int32_t kOldestStateVersion = 1;
constexpr int kStateV1Values = 8;
constexpr int kStateV2Values = 10;
constexpr int kStateV3Values = 11;
// Layout of the controller's own state: version, the editor zoom as a double,
// the keyboard as one byte (1 for shown), its transposition as an int32, the
// page that shows as one byte (0 for the engine, 1 for the modulation).
constexpr std::int32_t kControllerStateVersion = 3; // 2: transposition; 3: page

// The message that carries a key of the screen keyboard from the controller
// to the processor. Velocity 1..127 is a strike, 0 the release of the key.
constexpr const char* kNoteMessageId = "TaureonTorusClassicNote";
constexpr const char* kNoteMessageNote = "note";
constexpr const char* kNoteMessageVelocity = "velocity";

} // namespace torus_classic
