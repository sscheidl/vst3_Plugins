#pragma once

#include "patch.h"

#include <string>
#include <vector>

// Made-up dumps for the tests. No byte of them comes from a synth or a sound bank.
namespace taureon::herschel::synthetic {

inline Bytes PatchBytes(std::size_t size, unsigned seed) {
    Bytes bytes(size);
    unsigned state = seed * 2654435761u + 1u;
    for(auto& byte : bytes) {
        state = state * 1664525u + 1013904223u;
        byte = static_cast<std::uint8_t>(state >> 24);
    }
    return bytes;
}

// A patch with every known field inside its range and noise everywhere else.
inline Patch MakePatch(std::string_view name, unsigned seed) {
    Patch patch = *Patch::FromBytes(PatchBytes(kPatchSize, seed));
    for(const Field& field : PatchFields()) {
        const std::uint32_t span = field.maximum - field.minimum + 1u;
        patch.Set(field, field.minimum + (patch.Get(field) % span));
    }
    patch.SetName(name);
    return patch;
}

inline DumpObject MakeObject(std::string name, Bytes data) {
    DumpObject object;
    object.name = std::move(name);
    object.version = kRequestVersion;
    object.data = std::move(data);
    // The synth fills the last group of seven.
    while((object.data.size() + object.padding.size()) % 7 != 0)
        object.padding.push_back(0);
    return object;
}

inline std::vector<Bytes> Split(ByteView stream) {
    std::vector<Bytes> messages;
    SysexStream splitter;
    splitter.Feed(stream, [&](ByteView m) { messages.emplace_back(m.begin(), m.end()); });
    return messages;
}

} // namespace taureon::herschel::synthetic
