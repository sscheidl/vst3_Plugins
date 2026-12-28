#pragma once

#include "dump_receiver.h"
#include "fields.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace taureon::herschel {

inline constexpr std::size_t kPatchSize = 739;
inline constexpr std::size_t kOldPatchSize = 653; // UB-Xa with early firmware
inline constexpr std::size_t kProgramDataSize = 14;
inline constexpr std::size_t kProgramSize = 2 * kPatchSize + kProgramDataSize;
inline constexpr std::size_t kPatchNameLength = 16;

enum class PatchLayout {
    kCurrent, // 739 bytes or more
    kOld,     // 653 bytes: only the fields below kOldLayoutEnd are at the same place
};

// In old patches everything from here on is shifted, and not reliably known.
inline constexpr std::size_t kOldLayoutEnd = 97;

// The bytes of one patch. Every byte that no field covers stays as it came.
class Patch {
  public:
    // Accepts 653 bytes, or 739 and more.
    static std::optional<Patch> FromBytes(ByteView bytes);

    PatchLayout layout() const {
        return data_.size() < kPatchSize ? PatchLayout::kOld : PatchLayout::kCurrent;
    }
    const Bytes& bytes() const { return data_; }

    std::string Name() const; // without trailing spaces
    void SetName(std::string_view name);

    // Whether this patch's layout has the field.
    bool Has(const Field& field) const;
    std::uint32_t Get(const Field& field) const;
    // False if the patch has no such field or the value is out of its range.
    bool Set(const Field& field, std::uint32_t value);

    // Name of the vintage profile stored with the patch; empty for old patches.
    std::string VintageName() const;

  private:
    Bytes data_;
};

// "Current Program": upper patch, lower patch and 14 bytes of performance settings.
struct Program {
    Patch upper;
    Patch lower;
    std::array<std::uint8_t, kProgramDataSize> settings{};
    Bytes rest; // whatever follows

    static std::optional<Program> FromBytes(ByteView bytes);
    Bytes ToBytes() const;
};

// What a received object holds, judged by its name and size.
enum class ObjectKind { kPatch, kProgram, kOther };
ObjectKind Classify(const DumpObject& object);

} // namespace taureon::herschel
