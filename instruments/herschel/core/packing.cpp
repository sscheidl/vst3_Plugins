#include "packing.h"

#include <algorithm>

namespace taureon::herschel {

Bytes Pack7(ByteView data) {
    Bytes packed;
    packed.reserve(data.size() + data.size() / 7 + 1);
    for(std::size_t start = 0; start < data.size(); start += 7) {
        const std::size_t count = std::min<std::size_t>(7, data.size() - start);
        std::uint8_t high_bits = 0;
        for(std::size_t i = 0; i < count; ++i)
            high_bits |= static_cast<std::uint8_t>((data[start + i] >> 7) << i);
        packed.push_back(high_bits);
        for(std::size_t i = 0; i < count; ++i)
            packed.push_back(data[start + i] & 0x7F);
    }
    return packed;
}

Bytes Unpack7(ByteView packed) {
    Bytes data;
    data.reserve(packed.size());
    for(std::size_t start = 0; start < packed.size(); start += 8) {
        const std::uint8_t high_bits = packed[start];
        const std::size_t end = std::min(start + 8, packed.size());
        for(std::size_t i = start + 1; i < end; ++i)
            data.push_back(static_cast<std::uint8_t>(
                (packed[i] & 0x7F) | (((high_bits >> (i - start - 1)) & 1) << 7)));
    }
    return data;
}

std::uint8_t XorChecksum(ByteView bytes) {
    std::uint8_t sum = 0;
    for(const std::uint8_t byte : bytes)
        sum ^= byte;
    return sum;
}

} // namespace taureon::herschel
