#include "nrpn.h"

namespace taureon::herschel {

std::array<ShortMessage, 4> EncodeNrpn(std::uint8_t channel, NrpnAddress address,
                                       std::uint16_t value) {
    const auto status = static_cast<std::uint8_t>(0xB0 | (channel & 0x0F));
    const std::uint16_t limited = value > 0x3FFF ? 0x3FFF : value;
    return {{{status, 99, static_cast<std::uint8_t>(address.module & 0x7F)},
             {status, 98, static_cast<std::uint8_t>(address.index & 0x7F)},
             {status, 6, static_cast<std::uint8_t>(limited >> 7)},
             {status, 38, static_cast<std::uint8_t>(limited & 0x7F)}}};
}

std::optional<NrpnChange> NrpnDecoder::Feed(std::uint8_t status, std::uint8_t data1,
                                            std::uint8_t data2) {
    if((status & 0xF0) != 0xB0 || data1 > 0x7F || data2 > 0x7F)
        return std::nullopt;
    const auto number = static_cast<std::uint8_t>(status & 0x0F);
    Channel& channel = channels_[number];
    switch(data1) {
        case 99:
            channel.module = data2;
            channel.high.reset();
            break;
        case 98:
            channel.index = data2;
            channel.high.reset();
            break;
        case 100:
        case 101: channel = {}; break;
        case 6:
        case 38: {
            // 127/127 is MIDI's "no parameter selected".
            if(!channel.module || !channel.index
               || (*channel.module == 0x7F && *channel.index == 0x7F))
                break;
            const NrpnAddress address{*channel.module, *channel.index};
            if(data1 == 6) {
                channel.high = data2;
                return NrpnChange{number, address, static_cast<std::uint16_t>(data2 << 7), false};
            }
            if(!channel.high)
                break;
            return NrpnChange{number, address,
                              static_cast<std::uint16_t>((*channel.high << 7) | data2), true};
        }
        default: break;
    }
    return std::nullopt;
}

} // namespace taureon::herschel
