#pragma once

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstattributes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace taureon::herschel {

// Texts and bytes as a length and the content, with a limit for reading.
inline bool WriteBlock(Steinberg::IBStreamer& stream, const void* data, std::size_t size) {
    const auto length = static_cast<Steinberg::int32>(size);
    return stream.writeInt32(length)
           && (length == 0 || stream.writeRaw(const_cast<void*>(data), length) == length);
}

template <typename Container>
bool ReadBlock(Steinberg::IBStreamer& stream, Container& out, std::int32_t limit) {
    Steinberg::int32 length = 0;
    if(!stream.readInt32(length) || length < 0 || length > limit)
        return false;
    out.resize(static_cast<std::size_t>(length));
    return length == 0 || stream.readRaw(out.data(), length) == length;
}

inline void SetText(Steinberg::Vst::IAttributeList& list, const char* id, const std::string& text) {
    list.setBinary(id, text.data(), static_cast<Steinberg::uint32>(text.size()));
}

inline std::string GetText(Steinberg::Vst::IAttributeList& list, const char* id) {
    const void* data = nullptr;
    Steinberg::uint32 size = 0;
    if(list.getBinary(id, data, size) != Steinberg::kResultOk || !data)
        return {};
    return {static_cast<const char*>(data), size};
}

} // namespace taureon::herschel
