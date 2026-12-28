#pragma once

#include <cstdint>
#include <cstring>

namespace taureon::herschel {

enum class SampleFormat { kFloat32, kInt16, kInt24, kInt32 };

constexpr std::uint32_t BytesPerSample(SampleFormat format) {
    return format == SampleFormat::kInt16 ? 2 : format == SampleFormat::kInt24 ? 3 : 4;
}

inline float ReadSample(const std::uint8_t* at, SampleFormat format) {
    switch(format) {
        case SampleFormat::kFloat32: {
            float value;
            std::memcpy(&value, at, sizeof(value));
            return value;
        }
        case SampleFormat::kInt16: {
            std::int16_t value;
            std::memcpy(&value, at, sizeof(value));
            return static_cast<float>(value) / 32768.0f;
        }
        case SampleFormat::kInt24: {
            const std::uint32_t bits = (std::uint32_t{at[0]} << 8) | (std::uint32_t{at[1]} << 16)
                                       | (std::uint32_t{at[2]} << 24);
            return static_cast<float>(static_cast<std::int32_t>(bits)) / 2147483648.0f;
        }
        case SampleFormat::kInt32: {
            std::int32_t value;
            std::memcpy(&value, at, sizeof(value));
            return static_cast<float>(value) / 2147483648.0f;
        }
    }
    return 0.0f;
}

// Picks two neighbouring channels out of interleaved frames. If the second one does not
// exist (mono device), the first is used for both sides.
inline void PickStereo(const std::uint8_t* in, std::uint32_t frames, std::uint32_t channels,
                       std::uint32_t first, SampleFormat format, float* out) {
    const std::uint32_t bytes = BytesPerSample(format);
    const std::uint32_t left = first < channels ? first : 0;
    const std::uint32_t right = left + 1 < channels ? left + 1 : left;
    for(std::uint32_t i = 0; i < frames; ++i, in += std::size_t{channels} * bytes) {
        *out++ = ReadSample(in + std::size_t{left} * bytes, format);
        *out++ = ReadSample(in + std::size_t{right} * bytes, format);
    }
}

} // namespace taureon::herschel
