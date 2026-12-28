#include "patch.h"

#include <algorithm>

namespace taureon::herschel {

namespace {

constexpr std::size_t kNameAt = 78;
constexpr std::size_t kVintageNameAt = 733;
constexpr std::size_t kVintageNameLength = 6;

char Printable(unsigned value) {
    return value >= 0x20 && value <= 0x7E ? static_cast<char>(value) : ' ';
}

void TrimRight(std::string& text) {
    text.erase(text.find_last_not_of(' ') + 1);
}

} // namespace

std::optional<Patch> Patch::FromBytes(ByteView bytes) {
    if(bytes.size() != kOldPatchSize && bytes.size() < kPatchSize)
        return std::nullopt;
    Patch patch;
    patch.data_.assign(bytes.begin(), bytes.end());
    return patch;
}

// Two characters share a 16-bit word: the first in bits 7 to 13, the second in bits 0
// to 6, low byte first.
std::string Patch::Name() const {
    std::string name;
    for(std::size_t i = 0; i < kPatchNameLength; i += 2) {
        const unsigned word = data_[kNameAt + i] | (data_[kNameAt + i + 1] << 8);
        name.push_back(Printable((word >> 7) & 0x7F));
        name.push_back(Printable(word & 0x7F));
    }
    TrimRight(name);
    return name;
}

void Patch::SetName(std::string_view name) {
    for(std::size_t i = 0; i < kPatchNameLength; i += 2) {
        const auto at = [&](std::size_t position) -> unsigned {
            return static_cast<unsigned char>(
                position < name.size() ? Printable(static_cast<unsigned char>(name[position]))
                                       : ' ');
        };
        const unsigned word = (at(i) << 7) | at(i + 1);
        data_[kNameAt + i] = static_cast<std::uint8_t>(word & 0xFF);
        data_[kNameAt + i + 1] = static_cast<std::uint8_t>(word >> 8);
    }
}

bool Patch::Has(const Field& field) const {
    return layout() == PatchLayout::kCurrent
           || field.offset + std::size_t{field.width} <= kOldLayoutEnd;
}

std::uint32_t Patch::Get(const Field& field) const {
    if(!Has(field))
        return 0;
    std::uint32_t value = data_[field.offset];
    if(field.width == 2)
        value |= static_cast<std::uint32_t>(data_[field.offset + std::size_t{1}]) << 8;
    return value;
}

bool Patch::Set(const Field& field, std::uint32_t value) {
    if(!Has(field) || value < field.minimum || value > field.maximum)
        return false;
    data_[field.offset] = static_cast<std::uint8_t>(value & 0xFF);
    if(field.width == 2)
        data_[field.offset + std::size_t{1}] = static_cast<std::uint8_t>(value >> 8);
    return true;
}

std::string Patch::VintageName() const {
    if(layout() != PatchLayout::kCurrent)
        return {};
    std::string name;
    for(std::size_t i = 0; i < kVintageNameLength; ++i)
        name.push_back(Printable(data_[kVintageNameAt + i]));
    TrimRight(name);
    return name;
}

std::optional<Program> Program::FromBytes(ByteView bytes) {
    if(bytes.size() < kProgramSize)
        return std::nullopt;
    const auto upper = Patch::FromBytes(bytes.first(kPatchSize));
    const auto lower = Patch::FromBytes(bytes.subspan(kPatchSize, kPatchSize));
    if(!upper || !lower)
        return std::nullopt;
    Program program{*upper, *lower, {}, {}};
    const ByteView settings = bytes.subspan(2 * kPatchSize, kProgramDataSize);
    std::copy(settings.begin(), settings.end(), program.settings.begin());
    const ByteView rest = bytes.subspan(kProgramSize);
    program.rest.assign(rest.begin(), rest.end());
    return program;
}

Bytes Program::ToBytes() const {
    Bytes out = upper.bytes();
    out.insert(out.end(), lower.bytes().begin(), lower.bytes().end());
    out.insert(out.end(), settings.begin(), settings.end());
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

ObjectKind Classify(const DumpObject& object) {
    const std::size_t size = object.data.size();
    const std::string_view name = object.name;
    if(name == "Current Program")
        return size >= kProgramSize ? ObjectKind::kProgram : ObjectKind::kOther;
    const bool patch_name =
        name.starts_with("PatchX ") || name == "Upper Patch" || name == "Lower Patch";
    if(patch_name && (size == kOldPatchSize || size >= kPatchSize))
        return ObjectKind::kPatch;
    return ObjectKind::kOther;
}

} // namespace taureon::herschel
