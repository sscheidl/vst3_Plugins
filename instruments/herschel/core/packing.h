#pragma once

#include "sysex_stream.h"

namespace taureon::herschel {

// 8-bit data in 7-bit MIDI bytes: one byte with the high bits, then up to seven data
// bytes. Bit 0 of the first byte belongs to the first data byte. This is the order the
// synth uses; the MIDI File Dump standard describes the opposite one (docs/PROTOCOL.md).
Bytes Pack7(ByteView data);
Bytes Unpack7(ByteView packed);

// XOR of all bytes.
std::uint8_t XorChecksum(ByteView bytes);

} // namespace taureon::herschel
