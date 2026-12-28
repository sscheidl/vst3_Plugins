#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace taureon::herschel {

// A parameter address as the synth's manual lists it: MSB (module) and LSB (index).
struct NrpnAddress {
    std::uint8_t module = 0;
    std::uint8_t index = 0;
    bool operator==(const NrpnAddress&) const = default;
};

struct NrpnChange {
    std::uint8_t channel = 0; // 0 to 15
    NrpnAddress address;
    std::uint16_t value = 0; // 0 to 16383
    // False after CC 6 alone: the low seven bits are still to come, or never do.
    bool complete = false;
    bool operator==(const NrpnChange&) const = default;
};

using ShortMessage = std::array<std::uint8_t, 3>;

// CC 99, CC 98, CC 6, CC 38.
std::array<ShortMessage, 4> EncodeNrpn(std::uint8_t channel, NrpnAddress address,
                                       std::uint16_t value);

// Reads NRPN from channel messages, per MIDI channel. Selecting an RPN (CC 100 or 101)
// ends the NRPN selection, so data entry for an RPN is never taken for an NRPN value.
class NrpnDecoder {
  public:
    std::optional<NrpnChange> Feed(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);
    void Reset() { channels_ = {}; }

  private:
    struct Channel {
        std::optional<std::uint8_t> module;
        std::optional<std::uint8_t> index;
        std::optional<std::uint8_t> high;
    };
    std::array<Channel, 16> channels_{};
};

} // namespace taureon::herschel
