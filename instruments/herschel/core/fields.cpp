#include "fields.h"

#include <array>
#include <cstdio>

namespace taureon::herschel {

namespace {

using K = FieldKind;
using G = FieldGroup;

constexpr const char* kLfoShapes[] = {"Sine",     "Saw",         "Square",       "Reverse saw",
                                      "S&H",      "Triangle",    "Sample+hold",  "Noise"};
constexpr const char* kLfoMods[] = {"Key track", "Envelope", "Tempo", "Key trig"};
constexpr const char* kChannel1Sends[] = {"Osc 1", "Osc 2", "Filter"};
constexpr const char* kChannel2Sends[] = {"Osc 1", "Osc 2", "Volume"};
constexpr const char* kChannelMods[] = {"Quantize", "Invert"};
constexpr const char* kEnvelopeMods[] = {"Flip", "Repeat", "Retrig", "Loop", "Legato"};
constexpr const char* kOscMode[] = {"Osc 2 sync", "Osc 2 F-Env"};
constexpr const char* kOsc1State[] = {"On", "Inv freq", "Inv PW"};
constexpr const char* kOscShapes[] = {"Pulse", "Saw", "Triangle"};
constexpr const char* kOsc2Level[] = {"Half", "Full", "Off"};
constexpr const char* kFilterModes[] = {"Track", "4-pole"};
constexpr const char* kPortamentoModes[] = {"Match", "Quantize", "Bend", "Exponential"};
constexpr const char* kArpModes[] = {"Up",      "Down",    "Inclusive", "Exclusive",
                                     "Random",  "As played", "Up x2",   "Down x2",
                                     "Up x3",   "Down x3", "Up x2/x3",  "Down x2/x3"};
constexpr const char* kNoteValues[] = {"1/4",  "1/8",  "1/16", "1/32",
                                       "1/4 T", "1/8 T", "1/16 T"};
constexpr const char* kClockSync[] = {"Global", "Retrigger"};

constexpr const char* kSources[] = {
    "None",          "Ch. pressure", "Poly pressure", "Breath",        "Mod 1 env",
    "Mod 2 env",     "Mod 1",        "Mod 2",         "Expression",    "Cutoff",
    "Filter env",    "Key track",    "Key track poly", "Loudness env", "Main LFO",
    "2nd LFO",       "Noise",        "Mod wheel",     "Osc 1",         "Osc 2",
    "Pulse width 1", "Pulse width 2", "Pitch bend",   "Resonance",     "Voice slewer",
    "Perform. ch.",  "Pan left",     "Pan right",     "Velocity",      "Spread",
    "General 1",     "General 2",    "General 3",     "General 4",     "Wheel up",
    "Wheel down",    "MPE timbre",   "MPE pitch",     "MPE pressure",  "8 left/8 right",
    "Flip-flop",     "Spiral",       "Osc 1 drift",   "Osc 2 drift",   "Filter drift"};
constexpr const char* kDestinations[] = {
    "None",           "Butter input",  "Filter attack",  "Filter decay",  "Cutoff",
    "Filter mod",     "Noise",         "Filter release", "Resonance",     "Filter sustain",
    "Loud. attack",   "Loud. decay",   "Loud. release",  "Loud. sustain", "Mod 1 amount",
    "Mod 2 amount",   "LFO phase",     "LFO rate",       "Osc 1 PW",      "Osc 1 pitch",
    "Osc 2 detune",   "Osc 2 PW",      "Osc 2 pitch",    "Panning",       "Portamento",
    "Perf. LFO amt",  "Perf. LFO rate", "Master tune",   "Voice detune",  "Volume",
    "Cutoff LFO",     "Osc 1 mod",     "Osc 1 F-Env",    "Osc 2 mod",     "Osc 2 F-Env",
    "PW 1 mod",       "PW 2 mod",      "Pan left mod",   "Pan right mod", "Osc drift amt",
    "Osc drift rate", "Filt. drift amt", "Filt. drift rate"};

constexpr Field Wide(std::uint16_t offset, K kind, G group, const char* label,
                     std::uint8_t module, std::uint8_t index) {
    return {offset, 2, 0, 65535, kind, group, label, {}, {module, index}};
}

constexpr Field Number(std::uint16_t offset, std::uint16_t low, std::uint16_t high, G group,
                       const char* label, std::uint8_t module, std::uint8_t index) {
    return {offset, 1, low, high, K::kNumber, group, label, {}, {module, index}};
}

constexpr Field Switch(std::uint16_t offset, G group, const char* label, std::uint8_t module,
                       std::uint8_t index) {
    return {offset, 1, 0, 1, K::kSwitch, group, label, {}, {module, index}};
}

template <std::size_t N>
constexpr Field Choice(std::uint16_t offset, const char* const (&names)[N], G group,
                       const char* label, std::uint8_t module, std::uint8_t index) {
    return {offset, 1, 0, N - 1, K::kChoice, group, label, names, {module, index}};
}

template <std::size_t N>
constexpr Field Flags(std::uint16_t offset, const char* const (&names)[N], G group,
                      const char* label, std::uint8_t module, std::uint8_t index) {
    return {offset, 1, 0, (1 << N) - 1, K::kFlags, group, label, names, {module, index}};
}

constexpr Field Pan(std::uint16_t offset, const char* label, std::uint8_t index) {
    return {offset, 1, 0, 255, K::kPan, G::kVintage, label, {}, {17, index}};
}

// The limits are those of the analysed editor (firmware 0.3.12x); the manual of 0.3.110
// gives smaller ones for the matrix.
constexpr Field Source(std::uint16_t offset, const char* label, std::uint8_t index) {
    return {offset, 1, 0, 44, K::kChoice, G::kMatrix, label, kSources, {6, index}};
}

constexpr Field Destination(std::uint16_t offset, const char* label, std::uint8_t index) {
    return {offset, 1, 0, 42, K::kChoice, G::kMatrix, label, kDestinations, {6, index}};
}

constexpr Field kFields[] = {
    // Oscillators
    Wide(48, K::kSigned, G::kOscillators, "Osc 1 pitch", 4, 1),
    Choice(111, kOscShapes, G::kOscillators, "Osc 1 shape", 4, 6),
    Wide(46, K::kLevel, G::kOscillators, "Osc 1 pulse width", 4, 0),
    Flags(110, kOsc1State, G::kOscillators, "Osc 1 state", 4, 5),
    Number(112, 0, 5, G::kOscillators, "Osc 1 quantize", 4, 23),
    Wide(52, K::kSigned, G::kOscillators, "Osc 2 pitch", 4, 3),
    Wide(4, K::kSigned, G::kOscillators, "Osc 2 detune", 0, 2),
    Choice(114, kOscShapes, G::kOscillators, "Osc 2 shape", 4, 8),
    Wide(50, K::kLevel, G::kOscillators, "Osc 2 pulse width", 4, 2),
    Choice(113, kOsc2Level, G::kOscillators, "Osc 2 level", 4, 7),
    Number(115, 0, 5, G::kOscillators, "Osc 2 quantize", 4, 24),
    Flags(108, kOscMode, G::kOscillators, "Mode", 4, 4),
    Number(109, 1, 63, G::kOscillators, "F-Env range", 4, 21),
    Number(116, 6, 63, G::kOscillators, "Mod depth 1", 4, 13),
    Number(117, 6, 63, G::kOscillators, "Mod depth 2", 4, 22),
    Number(118, 0, 255, G::kOscillators, "PWM depth 1", 4, 14),
    Number(119, 0, 255, G::kOscillators, "PWM depth 2", 4, 25),
    // Filter
    Wide(54, K::kLevel, G::kFilter, "Cutoff", 5, 0),
    Wide(56, K::kLevel, G::kFilter, "Resonance", 5, 1),
    Wide(58, K::kLevel, G::kFilter, "Envelope amount", 5, 2),
    Wide(60, K::kLevel, G::kFilter, "Noise", 5, 3),
    Flags(120, kFilterModes, G::kFilter, "Mode", 5, 4),
    Number(121, 0, 64, G::kFilter, "Track amount", 5, 24),
    Number(122, 0, 127, G::kFilter, "Envelope range", 5, 10),
    Number(123, 0, 127, G::kFilter, "Cutoff range", 5, 7),
    Number(124, 0, 127, G::kFilter, "LFO range", 5, 13),
    Number(125, 0, 96, G::kFilter, "Pedal range", 5, 17),
    // Envelopes
    Wide(20, K::kLevel, G::kFilterEnvelope, "Attack", 3, 0),
    Wide(22, K::kLevel, G::kFilterEnvelope, "Decay", 3, 1),
    Wide(24, K::kLevel, G::kFilterEnvelope, "Sustain", 3, 2),
    Wide(26, K::kLevel, G::kFilterEnvelope, "Release", 3, 3),
    Flags(106, kEnvelopeMods, G::kFilterEnvelope, "Mode", 3, 13),
    Wide(28, K::kLevel, G::kLoudnessEnvelope, "Attack", 3, 4),
    Wide(30, K::kLevel, G::kLoudnessEnvelope, "Decay", 3, 5),
    Wide(32, K::kLevel, G::kLoudnessEnvelope, "Sustain", 3, 6),
    Wide(34, K::kLevel, G::kLoudnessEnvelope, "Release", 3, 7),
    Wide(44, K::kLevel, G::kLoudnessEnvelope, "Pedal release", 3, 12),
    Flags(107, kEnvelopeMods, G::kLoudnessEnvelope, "Mode", 3, 14),
    Number(154, 0, 127, G::kLoudnessEnvelope, "LFO range", 16, 8),
    // Modulation
    Wide(12, K::kLevel, G::kLfo, "Rate", 2, 1),
    Choice(101, kLfoShapes, G::kLfo, "Shape", 2, 6),
    Wide(14, K::kLevel, G::kLfo, "Phase", 2, 2),
    Wide(10, K::kLevel, G::kLfo, "Retrigger point", 2, 0),
    Flags(100, kLfoMods, G::kLfo, "Mode", 2, 5),
    Wide(16, K::kLevel, G::kChannel1, "Amount", 2, 3),
    Flags(102, kChannel1Sends, G::kChannel1, "Sends", 2, 7),
    Flags(103, kChannelMods, G::kChannel1, "Mode", 2, 8),
    Wide(38, K::kLevel, G::kChannel1, "Env delay", 3, 9),
    Wide(36, K::kLevel, G::kChannel1, "Env attack", 3, 8),
    Wide(18, K::kLevel, G::kChannel2, "Amount", 2, 4),
    Flags(104, kChannel2Sends, G::kChannel2, "Sends", 2, 9),
    Flags(105, kChannelMods, G::kChannel2, "Mode", 2, 10),
    Wide(42, K::kLevel, G::kChannel2, "Env delay", 3, 11),
    Wide(40, K::kLevel, G::kChannel2, "Env attack", 3, 10),
    // Voices
    Wide(8, K::kLevel, G::kVoices, "Volume", 1, 0),
    Switch(94, G::kVoices, "Unison", 0, 4),
    Number(95, 1, 8, G::kVoices, "Poly voices", 0, 5),
    Number(96, 1, 16, G::kVoices, "Unison voices", 0, 6),
    Wide(6, K::kLevel, G::kVoices, "Voice detune", 0, 3),
    Wide(0, K::kLevel, G::kVoices, "Portamento", 0, 0),
    Wide(2, K::kLevel, G::kVoices, "Portamento bend", 0, 1),
    Flags(97, kPortamentoModes, G::kVoices, "Porta mode", 0, 7),
    Number(98, 0, 255, G::kVoices, "Porta spread", 0, 11),
    Number(99, 0, 255, G::kVoices, "Porta range", 0, 12),
    Number(152, 0, 127, G::kVoices, "MIDI transpose", 9, 0),
    Number(153, 40, 240, G::kVoices, "Tempo (BPM)", 9, 1),
    // Arpeggiator and sequencer
    Switch(142, G::kArpeggiator, "Arpeggiator", 8, 0),
    Choice(143, kArpModes, G::kArpeggiator, "Mode", 8, 1),
    Switch(144, G::kArpeggiator, "Hold", 8, 2),
    Choice(145, kNoteValues, G::kArpeggiator, "Note value", 8, 3),
    Number(146, 0, 99, G::kArpeggiator, "Gate", 8, 4),
    Choice(147, kClockSync, G::kArpeggiator, "Sync", 8, 5),
    Number(148, 1, 6, G::kArpeggiator, "Octaves", 8, 6),
    Number(149, 0, 10, G::kArpeggiator, "Swing", 8, 7),
    Number(150, 0, 10, G::kArpeggiator, "Repeat", 8, 8),
    Number(667, 0, 128, G::kSequencer, "Steps", 19, 0),
    Choice(668, kNoteValues, G::kSequencer, "Note value", 19, 1),
    Number(669, 0, 99, G::kSequencer, "Gate", 19, 2),
    Choice(670, kClockSync, G::kSequencer, "Sync", 19, 3),
    // Modulation matrix: source, destination, amount for each bus
    Source(126, "Source 1", 8),
    Destination(127, "Destination 1", 9),
    Wide(62, K::kSigned, G::kMatrix, "Amount 1", 6, 0),
    Source(128, "Source 2", 10),
    Destination(129, "Destination 2", 11),
    Wide(64, K::kSigned, G::kMatrix, "Amount 2", 6, 1),
    Source(130, "Source 3", 12),
    Destination(131, "Destination 3", 13),
    Wide(66, K::kSigned, G::kMatrix, "Amount 3", 6, 2),
    Source(132, "Source 4", 14),
    Destination(133, "Destination 4", 15),
    Wide(68, K::kSigned, G::kMatrix, "Amount 4", 6, 3),
    Source(134, "Source 5", 16),
    Destination(135, "Destination 5", 17),
    Wide(70, K::kSigned, G::kMatrix, "Amount 5", 6, 4),
    Source(136, "Source 6", 18),
    Destination(137, "Destination 6", 19),
    Wide(72, K::kSigned, G::kMatrix, "Amount 6", 6, 5),
    Source(138, "Source 7", 20),
    Destination(139, "Destination 7", 21),
    Wide(74, K::kSigned, G::kMatrix, "Amount 7", 6, 6),
    Source(140, "Source 8", 22),
    Destination(141, "Destination 8", 23),
    Wide(76, K::kSigned, G::kMatrix, "Amount 8", 6, 7),
    // Vintage (the manual says Atrophy). The pan positions are inferred from dumps.
    Number(151, 0, 1, G::kVintage, "Profile switch", 7, 17),
    Pan(717, "Pan voice 1", 0),
    Pan(718, "Pan voice 2", 1),
    Pan(719, "Pan voice 3", 2),
    Pan(720, "Pan voice 4", 3),
    Pan(721, "Pan voice 5", 4),
    Pan(722, "Pan voice 6", 5),
    Pan(723, "Pan voice 7", 6),
    Pan(724, "Pan voice 8", 7),
    Pan(725, "Pan voice 9", 8),
    Pan(726, "Pan voice 10", 9),
    Pan(727, "Pan voice 11", 10),
    Pan(728, "Pan voice 12", 11),
    Pan(729, "Pan voice 13", 12),
    Pan(730, "Pan voice 14", 13),
    Pan(731, "Pan voice 15", 14),
    Pan(732, "Pan voice 16", 15),
};

} // namespace

const char* ToString(FieldGroup group) {
    switch(group) {
        case G::kOscillators: return "OSCILLATORS";
        case G::kFilter: return "FILTER";
        case G::kFilterEnvelope: return "FILTER ENVELOPE";
        case G::kLoudnessEnvelope: return "LOUDNESS ENVELOPE";
        case G::kLfo: return "LFO";
        case G::kChannel1: return "MODULATION 1 (PITCH, FILTER)";
        case G::kChannel2: return "MODULATION 2 (PULSE WIDTH, VOLUME)";
        case G::kVoices: return "VOICES";
        case G::kArpeggiator: return "ARPEGGIATOR";
        case G::kSequencer: return "SEQUENCER";
        case G::kMatrix: return "MODULATION MATRIX";
        case G::kVintage: return "VINTAGE";
    }
    return "";
}

std::span<const Field> PatchFields() {
    return kFields;
}

const Field* FindField(std::size_t offset) {
    for(const Field& field : kFields)
        if(field.offset == offset)
            return &field;
    return nullptr;
}

const Field* FindField(NrpnAddress address) {
    for(const Field& field : kFields)
        if(field.nrpn == address)
            return &field;
    return nullptr;
}

std::string FormatValue(const Field& field, std::uint32_t value) {
    char text[32];
    if(value < field.minimum || value > field.maximum) {
        std::snprintf(text, sizeof(text), "%u ?", value);
        return text;
    }
    switch(field.kind) {
        case K::kLevel:
            std::snprintf(text, sizeof(text), "%.1f %%", 100.0 * value / 65535.0);
            return text;
        case K::kSigned: {
            const double centred = static_cast<double>(value) - 32768.0;
            const double percent = 100.0 * centred / (centred < 0.0 ? 32768.0 : 32767.0);
            std::snprintf(text, sizeof(text), centred == 0.0 ? "%.1f %%" : "%+.1f %%", percent);
            return text;
        }
        case K::kPan:
            if(value == 128)
                return "C";
            std::snprintf(text, sizeof(text), "%c%u", value < 128 ? 'L' : 'R',
                          value < 128 ? 128 - value : value - 128);
            return text;
        case K::kSwitch: return value ? "On" : "Off";
        case K::kChoice: return field.names[value];
        case K::kFlags: {
            std::string set;
            for(std::size_t bit = 0; bit < field.names.size(); ++bit) {
                if(!((value >> bit) & 1))
                    continue;
                if(!set.empty())
                    set += ", ";
                set += field.names[bit];
            }
            return set.empty() ? "\xE2\x80\x93" : set; // en dash
        }
        case K::kNumber: break;
    }
    std::snprintf(text, sizeof(text), "%u", value);
    return text;
}

} // namespace taureon::herschel
