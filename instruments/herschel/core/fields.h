#pragma once

#include "nrpn.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace taureon::herschel {

// How a stored number is meant.
enum class FieldKind : std::uint8_t {
    kLevel,  // 0 to 65535, shown as 0 to 100 %
    kSigned, // 0 to 65535 around 32768, shown as −100 to +100 %
    kNumber, // the number itself
    kPan,    // 0 to 255 around 128
    kSwitch, // off, on
    kChoice, // one of `names`
    kFlags,  // `names` are the bits, lowest first
};

enum class FieldGroup : std::uint8_t {
    kOscillators,
    kFilter,
    kFilterEnvelope,
    kLoudnessEnvelope,
    kLfo,
    kChannel1,
    kChannel2,
    kVoices,
    kArpeggiator,
    kSequencer,
    kMatrix,
    kVintage,
};

const char* ToString(FieldGroup group);

// One parameter of a patch: where it lies in the 739 bytes and how the synth names it
// over NRPN. docs/PROTOCOL.md says where each part of this table comes from.
struct Field {
    std::uint16_t offset;
    std::uint8_t width; // 1 or 2 bytes, low byte first
    std::uint16_t minimum;
    std::uint16_t maximum;
    FieldKind kind;
    FieldGroup group;
    const char* label;
    std::span<const char* const> names; // for kChoice and kFlags
    NrpnAddress nrpn;
};

// All known fields in display order. Offsets are unique and never overlap.
std::span<const Field> PatchFields();

// The field with this offset, or nullptr.
const Field* FindField(std::size_t offset);
const Field* FindField(NrpnAddress address);

// The value as text, for example "53.1 %", "+12.0 %", "Saw", "Sync, F-Env" or "–".
// A value outside the field's range is shown as a number with a question mark.
std::string FormatValue(const Field& field, std::uint32_t value);

inline constexpr std::size_t kMatrixBuses = 8;

} // namespace taureon::herschel
