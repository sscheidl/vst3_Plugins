#include "controller.h"

#include "editor.h"
#include "parameters.h"
#include "plugin_ids.h"
#include "state_io.h"
#include "value_text.h"
#include "view_layout.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace torus_classic {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// Typed text is read strictly (see value_text.h): one finite number,
// optionally the unit, nothing else. The SDK's own readers accept "foo" and
// "12junk". On failure the output value is left as it was.
bool ReadTyped(const TChar* string, const char* unit, double& value) {
    if(!string)
        return false;
    return ParseTypedNumber(StringConvert::convert(string), unit, value);
}

// Formats a value; a result that rounds to zero carries no minus sign.
void Print(String128 string, const char* format, double value) {
    char text[32];
    std::snprintf(text, sizeof(text), format, value);
    const char* shown = text;
    if(text[0] == '-' && std::strspn(text + 1, "0.") == std::strlen(text + 1))
        shown = text + 1;
    UString(string, 128).fromAscii(shown);
}

// A continuous parameter shown in its own unit: `scale` times the distance
// from `zero`, e.g. semitones around the centre or percent from 0.
class LinearParameter : public Parameter {
  public:
    LinearParameter(const TChar* title, ParamID tag, const char* unit, const TChar* unit16,
                    double zero, double scale, const char* format, ParamValue default_normalized)
    : Parameter(title, tag, unit16, default_normalized, 0, ParameterInfo::kCanAutomate),
      unit_(unit),
      zero_(zero),
      scale_(scale),
      format_(format) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        Print(string, format_, toPlain(normalized));
    }

    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        double plain = 0.0;
        if(!ReadTyped(string, unit_, plain))
            return false;
        normalized = toNormalized(plain); // out-of-range values are clamped
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return (Clamp01(normalized) - zero_) * scale_;
    }
    ParamValue toNormalized(ParamValue plain) const SMTG_OVERRIDE {
        return Clamp01(plain / scale_ + zero_);
    }

    OBJ_METHODS(LinearParameter, Parameter)

  private:
    const char* unit_;
    double zero_, scale_;
    const char* format_;
};

// Tune, in semitones. With free tuning off it is shown, and typed, in whole
// semitones: that is how it sounds then. `free` is the controller's flag.
class TuneParameter : public Parameter {
  public:
    TuneParameter(const TChar* title, ParamID tag, const bool* free)
    : Parameter(title, tag, STR16("st"), kDefaultTune, 0, ParameterInfo::kCanAutomate),
      free_(free) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        Print(string, *free_ ? "%.2f" : "%.0f", TuneSemitones(TuneSounding(normalized, *free_)));
    }

    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        double semitones = 0.0;
        if(!ReadTyped(string, "st", semitones))
            return false;
        normalized = TuneSounding(TuneNormalized(semitones), *free_); // clamped, then rounded
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return TuneSemitones(normalized);
    }
    ParamValue toNormalized(ParamValue semitones) const SMTG_OVERRIDE {
        return TuneNormalized(semitones);
    }

    OBJ_METHODS(TuneParameter, Parameter)

  private:
    const bool* free_;
};

// The low-pass over the output, shown as its cutoff; fully open reads "off".
class FilterParameter : public Parameter {
  public:
    FilterParameter(const TChar* title, ParamID tag)
    : Parameter(title, tag, STR16("Hz"), kDefaultFilter, 0, ParameterInfo::kCanAutomate) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        if(normalized >= 1.0)
            UString(string, 128).fromAscii("off");
        else
            Print(string, "%.0f", FilterHz(normalized));
    }

    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(string && EqualsIgnoringCase(StripUnit(StringConvert::convert(string), "Hz"), "off")) {
            normalized = 1.0;
            return true;
        }
        double hz = 0.0;
        if(!ReadTyped(string, "Hz", hz))
            return false;
        normalized = FilterNormalized(hz);
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE { return FilterHz(normalized); }
    ParamValue toNormalized(ParamValue hz) const SMTG_OVERRIDE { return FilterNormalized(hz); }

    OBJ_METHODS(FilterParameter, Parameter)
};

// A switch: "Off" and "On".
class SwitchParameter : public Parameter {
  public:
    SwitchParameter(const TChar* title, ParamID tag, ParamValue default_normalized,
                    int32 flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsList)
    : Parameter(title, tag, nullptr, default_normalized, 1, flags) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        UString(string, 128).fromAscii(IsOn(normalized) ? "On" : "Off");
    }

    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        const std::string_view word = StripUnit(text, "");
        if(EqualsIgnoringCase(word, "on") || word == "1")
            normalized = 1.0;
        else if(EqualsIgnoringCase(word, "off") || word == "0")
            normalized = 0.0;
        else
            return false;
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return IsOn(normalized) ? 1.0 : 0.0;
    }
    ParamValue toNormalized(ParamValue plain) const SMTG_OVERRIDE { return plain >= 0.5 ? 1.0 : 0.0; }

    OBJ_METHODS(SwitchParameter, Parameter)
};

// The synthesis model: six named steps. Display, typed text, normalized
// values and the engine all go through ModelIndex().
class ModelParameter : public Parameter {
  public:
    ModelParameter(const TChar* title, ParamID tag)
    : Parameter(title, tag, nullptr, kDefaultModel, kModelSteps,
                ParameterInfo::kCanAutomate | ParameterInfo::kIsList) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        UString(string, 128).fromAscii(kModelNames[ModelIndex(normalized)]);
    }

    // A model's name, in any case, or its number from 1 to 6.
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        const std::string_view name = StripUnit(text, "");
        for(int model = 0; model < kModelCount; ++model) {
            if(EqualsIgnoringCase(name, kModelNames[model])) {
                normalized = ModelNormalized(model);
                return true;
            }
        }
        double number = 0.0;
        if(!ParseTypedNumber(text, "", number) || number != std::floor(number) || number < 1.0
           || number > kModelCount)
            return false;
        normalized = ModelNormalized(static_cast<int>(number) - 1);
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return ModelIndex(normalized);
    }
    ParamValue toNormalized(ParamValue plain) const SMTG_OVERRIDE {
        return ModelNormalized(static_cast<int>(std::lround(std::clamp(plain, 0.0, 5.0))));
    }

    OBJ_METHODS(ModelParameter, Parameter)
};

// The number of voices: 4, 8 or 16. Chosen in the window; the host cannot
// automate it (no kCanAutomate) and no MIDI controller is assigned to it.
class PolyphonyParameter : public Parameter {
  public:
    PolyphonyParameter(const TChar* title, ParamID tag)
    : Parameter(title, tag, nullptr, kDefaultPolyphony, kPolyphonySteps, ParameterInfo::kIsList) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        Print(string, "%.0f", PolyphonyVoices(normalized));
    }

    // One of the offered numbers, optionally followed by "voices".
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        double voices = 0.0;
        if(!ReadTyped(string, "voices", voices))
            return false;
        for(int choice = 0; choice < kPolyphonyChoices; ++choice) {
            if(voices == kPolyphonyVoices[choice]) {
                normalized = PolyphonyNormalized(choice);
                return true;
            }
        }
        return false;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return PolyphonyIndex(normalized);
    }
    ParamValue toNormalized(ParamValue plain) const SMTG_OVERRIDE {
        return PolyphonyNormalized(
            static_cast<int>(std::lround(std::clamp(plain, 0.0, double{kPolyphonySteps}))));
    }

    OBJ_METHODS(PolyphonyParameter, Parameter)
};

// One of a few named choices of the modulation: a source, a shape, sum or
// product. Display, typed text and the modulation itself all go through
// ModStepIndex(). Chosen in the window, not for automation.
class ChoiceParameter : public Parameter {
  public:
    ChoiceParameter(const TChar* title, ParamID tag, const char* const* names, int count)
    : Parameter(title, tag, nullptr, 0.0, count - 1, ParameterInfo::kIsList),
      names_(names),
      count_(count) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        UString(string, 128).fromAscii(names_[ModStepIndex(normalized, count_ - 1)]);
    }

    // A choice's name, in any case, or its number from 1.
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        const std::string_view name = StripUnit(text, "");
        for(int choice = 0; choice < count_; ++choice) {
            if(EqualsIgnoringCase(name, names_[choice])) {
                normalized = ModStepNormalized(choice, count_ - 1);
                return true;
            }
        }
        double number = 0.0;
        if(!ParseTypedNumber(text, "", number) || number != std::floor(number) || number < 1.0
           || number > count_)
            return false;
        normalized = ModStepNormalized(static_cast<int>(number) - 1, count_ - 1);
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return ModStepIndex(normalized, count_ - 1);
    }
    ParamValue toNormalized(ParamValue plain) const SMTG_OVERRIDE {
        return ModStepNormalized(
            static_cast<int>(std::lround(std::clamp(plain, 0.0, double(count_ - 1)))), count_ - 1);
    }

    OBJ_METHODS(ChoiceParameter, Parameter)

  private:
    const char* const* names_;
    int count_;
};

// The rate of an LFO or of sample & hold. One control with two readings:
// free, it is a frequency; synchronised to the song, a note value. `sync` is
// the controller's flag for the switch beside it.
class RateParameter : public Parameter {
  public:
    RateParameter(const TChar* title, ParamID tag, const bool* sync, ParamValue default_normalized)
    : Parameter(title, tag, nullptr, default_normalized, 0, ParameterInfo::kCanAutomate),
      sync_(sync) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        if(*sync_) {
            UString(string, 128).fromAscii(kModDivisionNames[ModDivisionIndex(normalized)]);
            return;
        }
        char text[32];
        std::snprintf(text, sizeof(text), "%.2f Hz", ModRateHz(normalized));
        UString(string, 128).fromAscii(text);
    }

    // Free: a frequency, optionally with "Hz". Synchronised: a note value as
    // it is displayed ("1/8", "1/4T", "2 bars").
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        if(*sync_) {
            const std::string_view name = StripUnit(text, "");
            for(int division = 0; division < kModDivisionCount; ++division) {
                if(EqualsIgnoringCase(name, kModDivisionNames[division])) {
                    normalized = ModDivisionNormalized(division);
                    return true;
                }
            }
            return false;
        }
        double hz = 0.0;
        if(!ParseTypedNumber(text, "Hz", hz))
            return false;
        normalized = ModRateNormalized(hz);
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE { return ModRateHz(normalized); }
    ParamValue toNormalized(ParamValue hz) const SMTG_OVERRIDE { return ModRateNormalized(hz); }

    OBJ_METHODS(RateParameter, Parameter)

  private:
    const bool* sync_;
};

// A time of the envelope, shown in milliseconds below one second and in
// seconds from there.
class TimeParameter : public Parameter {
  public:
    TimeParameter(const TChar* title, ParamID tag, ParamValue default_normalized)
    : Parameter(title, tag, nullptr, default_normalized, 0, ParameterInfo::kCanAutomate) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        const double seconds = ModTimeSeconds(normalized);
        char text[32];
        if(seconds < 0.00995)
            std::snprintf(text, sizeof(text), "%.1f ms", seconds * 1000.0);
        else if(seconds < 0.9995)
            std::snprintf(text, sizeof(text), "%.0f ms", seconds * 1000.0);
        else
            std::snprintf(text, sizeof(text), "%.2f s", seconds);
        UString(string, 128).fromAscii(text);
    }

    // A number with "ms" or "s"; without a unit it counts as milliseconds.
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        double value = 0.0;
        if(ParseTypedNumber(text, "ms", value))
            normalized = ModTimeNormalized(value / 1000.0);
        else if(ParseTypedNumber(text, "s", value))
            normalized = ModTimeNormalized(value);
        else
            return false;
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return ModTimeSeconds(normalized);
    }
    ParamValue toNormalized(ParamValue seconds) const SMTG_OVERRIDE {
        return ModTimeNormalized(seconds);
    }

    OBJ_METHODS(TimeParameter, Parameter)
};

constexpr const char* kMixModeNames[2] = {"Sum", "Product"};

// The pitch wheel, shown in semitones on the firmware's 14-bit curve.
class PitchBendParameter : public Parameter {
  public:
    PitchBendParameter(const TChar* title, ParamID tag)
    : Parameter(title, tag, STR16("st"), kDefaultPitchBend, 0, ParameterInfo::kCanAutomate) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        Print(string, "%.2f", PitchBendSemitones(normalized));
    }

    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        double semitones = 0.0;
        if(!ReadTyped(string, "st", semitones))
            return false;
        normalized = PitchBendNormalized(semitones);
        return true;
    }

    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE {
        return PitchBendSemitones(normalized);
    }
    ParamValue toNormalized(ParamValue semitones) const SMTG_OVERRIDE {
        return PitchBendNormalized(semitones);
    }

    OBJ_METHODS(PitchBendParameter, Parameter)
};

} // namespace

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const tresult result = EditController::initialize(context);
    if(result != kResultOk)
        return result;

    // Tune sounds in whole semitones unless Tune Free is on.
    parameters.addParameter(new TuneParameter(STR16("Tune"), kParamTune, &tune_free_));
    const struct {
        const TChar* title;
        ParamID id;
        double default_value;
    } units[] = {{STR16("Structure"), kParamStructure, kDefaultStructure},
                 {STR16("Brightness"), kParamBrightness, kDefaultBrightness},
                 {STR16("Damping"), kParamDamping, kDefaultDamping},
                 {STR16("Position"), kParamPosition, kDefaultPosition},
                 {STR16("Excitation"), kParamExcitation, kDefaultExcitation}};
    for(const auto& unit : units)
        parameters.addParameter(new LinearParameter(unit.title, unit.id, "", nullptr, 0.0, 1.0,
                                                    "%.3f", unit.default_value));
    parameters.addParameter(new ModelParameter(STR16("Model"), kParamModel));
    parameters.addParameter(new LinearParameter(STR16("Volume"), kParamVolume, "%", STR16("%"),
                                                0.0, 100.0, "%.1f", kDefaultVolume));
    // The pitch wheel arrives as a parameter, the way VST3 delivers MIDI
    // controllers. It can be automated, has no knob and is not saved.
    parameters.addParameter(new PitchBendParameter(STR16("Pitch Bend"), kParamPitchBend));
    // Since 0.2.0, after the others so that their order stays as it was.
    parameters.addParameter(new FilterParameter(STR16("Filter"), kParamFilter));
    parameters.addParameter(
        new SwitchParameter(STR16("Tune Free"), kParamTuneFree, kDefaultTuneFree));
    // Since 0.3.0. A setting of the instrument more than of the sound: it is
    // saved with the project and reaches the processor like any parameter,
    // but it is not for automation.
    parameters.addParameter(new PolyphonyParameter(STR16("Polyphony"), kParamPolyphony));

    // Since 0.4.0: the modulation, in the order of ModSetting. Continuous
    // settings can be automated; lists and switches are chosen in the window.
    const int32 chosen = ParameterInfo::kIsList;
    const auto percent = [this](const TChar* title, ParamID id, double default_value) {
        parameters.addParameter(new LinearParameter(title, id, "%", STR16("%"), 0.0, 100.0, "%.0f",
                                                    default_value));
    };
    const auto input = [this](const TChar* source_title, const TChar* depth_title, unsigned source) {
        parameters.addParameter(
            new ChoiceParameter(source_title, ModParam(source), kModSourceNames, kModSourceCount));
        // -100 to +100 %, none in the middle.
        parameters.addParameter(new LinearParameter(depth_title, ModParam(source + 1), "%",
                                                    STR16("%"), 0.5, 200.0, "%.0f",
                                                    kModDefaultDepth));
    };
    const struct {
        const TChar *shape, *rate, *sync, *retrigger, *rate_source, *rate_depth;
        double default_rate;
    } lfos[kLfoCount] = {
        {STR16("LFO 1 Shape"), STR16("LFO 1 Rate"), STR16("LFO 1 Sync"), STR16("LFO 1 Retrigger"),
         STR16("LFO 1 Rate Mod Source"), STR16("LFO 1 Rate Mod Depth"), kModDefaultRate1},
        {STR16("LFO 2 Shape"), STR16("LFO 2 Rate"), STR16("LFO 2 Sync"), STR16("LFO 2 Retrigger"),
         STR16("LFO 2 Rate Mod Source"), STR16("LFO 2 Rate Mod Depth"), kModDefaultRate2}};
    for(int lfo = 0; lfo < kLfoCount; ++lfo) {
        const unsigned first = static_cast<unsigned>(lfo * kModSettingsPerLfo);
        parameters.addParameter(new ChoiceParameter(lfos[lfo].shape, ModParam(first + kModLfo1Shape),
                                                    kLfoShapeNames, kLfoShapeCount));
        parameters.addParameter(new RateParameter(lfos[lfo].rate, ModParam(first + kModLfo1Rate),
                                                  &sync_[lfo], lfos[lfo].default_rate));
        parameters.addParameter(
            new SwitchParameter(lfos[lfo].sync, ModParam(first + kModLfo1Sync), 0.0, chosen));
        parameters.addParameter(new SwitchParameter(lfos[lfo].retrigger,
                                                    ModParam(first + kModLfo1Retrigger), 0.0, chosen));
        input(lfos[lfo].rate_source, lfos[lfo].rate_depth, first + kModLfo1RateSource);
    }
    parameters.addParameter(
        new TimeParameter(STR16("Env Attack"), ModParam(kModEnvAttack), kModDefaultAttack));
    parameters.addParameter(
        new TimeParameter(STR16("Env Decay"), ModParam(kModEnvDecay), kModDefaultDecay));
    percent(STR16("Env Sustain"), ModParam(kModEnvSustain), kModDefaultSustain);
    parameters.addParameter(
        new TimeParameter(STR16("Env Release"), ModParam(kModEnvRelease), kModDefaultRelease));
    parameters.addParameter(new RateParameter(STR16("S&H Rate"), ModParam(kModSampleHoldRate),
                                              &sync_[kLfoCount], kModDefaultSampleHoldRate));
    parameters.addParameter(
        new SwitchParameter(STR16("S&H Sync"), ModParam(kModSampleHoldSync), 0.0, chosen));
    percent(STR16("S&H Smooth"), ModParam(kModSampleHoldSmooth), 0.0);
    parameters.addParameter(
        new ChoiceParameter(STR16("Mix Mode"), ModParam(kModMixMode), kMixModeNames, 2));
    input(STR16("Mix A Source"), STR16("Mix A Depth"), kModMixASource);
    input(STR16("Mix B Source"), STR16("Mix B Depth"), kModMixBSource);
    const struct {
        const TChar *source, *depth, *meter;
    } targets[kModTargetCount] = {
        {STR16("Tune Mod Source"), STR16("Tune Mod Depth"), STR16("Tune Modulated")},
        {STR16("Structure Mod Source"), STR16("Structure Mod Depth"), STR16("Structure Modulated")},
        {STR16("Brightness Mod Source"), STR16("Brightness Mod Depth"),
         STR16("Brightness Modulated")},
        {STR16("Damping Mod Source"), STR16("Damping Mod Depth"), STR16("Damping Modulated")},
        {STR16("Position Mod Source"), STR16("Position Mod Depth"), STR16("Position Modulated")}};
    for(int target = 0; target < kModTargetCount; ++target)
        input(targets[target].source, targets[target].depth, ModTargetSource(target));
    // The mod wheel and the aftertouch arrive as parameters, like the pitch
    // wheel: they can be automated, have no knob and are not saved.
    percent(STR16("Mod Wheel"), kParamModWheel, kDefaultModWheel);
    percent(STR16("Aftertouch"), kParamAftertouch, kDefaultAftertouch);
    // What a modulated knob currently sounds like: written by the processor
    // for the window, read only.
    for(int target = 0; target < kModTargetCount; ++target)
        parameters.addParameter(targets[target].meter, nullptr, 0, 0.0,
                                ParameterInfo::kIsReadOnly, MeterParam(target));
    return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    SavedValues values;
    if(!ReadSavedValues(state, values))
        return kResultFalse;
    // The switches first: the text of Tune and of the rates depends on them.
    setParamNormalized(kParamTuneFree, values[kSavedTuneFree]);
    for(const unsigned sync : {kModLfo1Sync, kModLfo2Sync, kModSampleHoldSync})
        setParamNormalized(ModParam(sync), values[static_cast<std::size_t>(kSavedModFirst) + sync]);
    for(int i = 0; i < kSavedParamCount; ++i)
        setParamNormalized(kFirstParam + static_cast<ParamID>(kSavedIndex[static_cast<std::size_t>(i)]),
                           values[static_cast<std::size_t>(i)]);
    // What a project does not store is back at rest, as in the processor.
    setParamNormalized(kParamPitchBend, kDefaultPitchBend);
    setParamNormalized(kParamModWheel, kDefaultModWheel);
    setParamNormalized(kParamAftertouch, kDefaultAftertouch);
    return kResultOk;
}

tresult PLUGIN_API Controller::setParamNormalized(ParamID tag, ParamValue value) {
    const tresult result = EditController::setParamNormalized(tag, AcceptedValue(tag, value));
    if(result != kResultOk)
        return result;
    if(tag == kParamTuneFree)
        tune_free_ = IsOn(getParamNormalized(tag));
    else if(tag == ModParam(kModLfo1Sync))
        sync_[0] = IsOn(getParamNormalized(tag));
    else if(tag == ModParam(kModLfo2Sync))
        sync_[1] = IsOn(getParamNormalized(tag));
    else if(tag == ModParam(kModSampleHoldSync))
        sync_[kLfoCount] = IsOn(getParamNormalized(tag));
    for(const OpenEditor& open : editors_)
        open.editor->ParameterChanged(tag, getParamNormalized(tag));
    return result;
}

tresult PLUGIN_API Controller::getState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    IBStreamer stream(state, kLittleEndian);
    if(!stream.writeInt32(kControllerStateVersion) || !stream.writeDouble(editor_.zoom)
       || !stream.writeInt8(editor_.keyboard ? 1 : 0) || !stream.writeInt32(editor_.transpose)
       || !stream.writeInt8(static_cast<int8>(editor_.page)))
        return kResultFalse;
    return kResultOk;
}

tresult PLUGIN_API Controller::setState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    // Read and check everything first; a damaged state changes nothing.
    IBStreamer stream(state, kLittleEndian);
    int32 version = 0;
    double zoom = 1.0;
    int8 keyboard = 1;
    int32 transpose = kKeyboardDefaultTranspose; // version 1 had none: the new start
    int8 page = 0;                               // before version 3: the engine's page
    if(!stream.readInt32(version) || version < 1 || version > kControllerStateVersion
       || !stream.readDouble(zoom) || !stream.readInt8(keyboard))
        return kResultFalse;
    if(version >= 2 && (!stream.readInt32(transpose) || transpose % 12 != 0
                        || transpose < -kKeyboardTransposeLimit
                        || transpose > kKeyboardTransposeLimit))
        return kResultFalse;
    if(version >= 3 && (!stream.readInt8(page) || page < 0 || page >= kEditorPageCount))
        return kResultFalse;
    if(!std::isfinite(zoom) || (keyboard != 0 && keyboard != 1))
        return kResultFalse;
    editor_.zoom = ClampEditorZoom(zoom); // a finite zoom outside 50..200 % is pulled in
    editor_.keyboard = keyboard != 0;
    editor_.transpose = transpose;
    editor_.page = page;
    for(const OpenEditor& open : editors_)
        open.editor->ApplySettings(editor_);
    return kResultOk;
}

bool Controller::PlayNote(int note) {
    return SendKey(note, kKeyboardVelocity);
}

bool Controller::ReleaseNote(int note) {
    return SendKey(note, 0);
}

bool Controller::SendKey(int note, int velocity) {
    if(note < 0 || note > 127)
        return false;
    IPtr<IMessage> message = owned(allocateMessage());
    if(!message || !message->getAttributes())
        return false; // the host offers no messages: nothing to play through
    message->setMessageID(kNoteMessageId);
    message->getAttributes()->setInt(kNoteMessageNote, note);
    message->getAttributes()->setInt(kNoteMessageVelocity, velocity);
    return sendMessage(message) == kResultOk;
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
    if(!name || std::strcmp(name, ViewType::kEditor) != 0)
        return nullptr;
    // The window holds a reference to this controller, so `this` outlives it.
    EditorCallbacks callbacks;
    callbacks.changed = [this](const EditorSettings& settings) { editor_ = settings; };
    // Window size and keyboard belong to the project: the host should offer to
    // save. They are not parameters; no performEdit goes out for them.
    callbacks.settled = [this] { setDirty(true); };
    callbacks.strike = [this](int note) { PlayNote(note); };
    callbacks.release = [this](int note) { ReleaseNote(note); };
    return new Editor(this, editor_, std::move(callbacks));
}

void Controller::editorAttached(EditorView* editor) {
    auto* own = dynamic_cast<Editor*>(editor);
    if(!own)
        return;
    for(const OpenEditor& open : editors_)
        if(open.view == editor)
            return; // attached twice: keep one entry
    editors_.push_back({editor, own});
}

void Controller::editorRemoved(EditorView* editor) {
    editors_.erase(std::remove_if(editors_.begin(), editors_.end(),
                                  [editor](const OpenEditor& open) { return open.view == editor; }),
                   editors_.end());
}

void Controller::editorDestroyed(EditorView* editor) {
    editorRemoved(editor);
}

tresult PLUGIN_API Controller::getMidiControllerAssignment(int32 busIndex, int16 channel,
                                                           CtrlNumber midiControllerNumber,
                                                           ParamID& id) {
    // Event bus 0, every MIDI channel.
    if(busIndex != 0 || channel < 0 || channel > 15)
        return kResultFalse;
    switch(midiControllerNumber) {
        case kPitchBend: id = kParamPitchBend; return kResultTrue;
        // For the modulation: the wheel and the channel pressure.
        case kCtrlModWheel: id = kParamModWheel; return kResultTrue;
        case kAfterTouch: id = kParamAftertouch; return kResultTrue;
        case kMidiCcTune: id = kParamTune; return kResultTrue;
        case kMidiCcStructure: id = kParamStructure; return kResultTrue;
        case kMidiCcBrightness: id = kParamBrightness; return kResultTrue;
        case kMidiCcDamping: id = kParamDamping; return kResultTrue;
        case kMidiCcPosition: id = kParamPosition; return kResultTrue;
        case kMidiCcExcitation: id = kParamExcitation; return kResultTrue;
        case kMidiCcModel: id = kParamModel; return kResultTrue;
        case kMidiCcVolume: id = kParamVolume; return kResultTrue;
        case kMidiCcFilter: id = kParamFilter; return kResultTrue;
        default: return kResultFalse;
    }
}

FUnknown* CreateControllerInstance(void*) {
    return Controller::createInstance(nullptr);
}

} // namespace torus_classic
