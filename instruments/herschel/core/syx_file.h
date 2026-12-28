#pragma once

#include "dump_receiver.h"

#include <string>
#include <vector>

namespace taureon::herschel {

// What a .syx file contains, as far as this program understands it.
struct SyxContent {
    std::vector<DumpObject> objects;
    std::vector<std::string> problems; // one line per damaged object
    std::size_t foreign_messages = 0;  // SysEx of other kinds
};

inline constexpr std::size_t kMaxSyxFileSize = 2 * 1024 * 1024;
inline constexpr std::size_t kMaxObjects = 1024;
inline constexpr std::size_t kMaxProblems = 100;

SyxContent ParseSyx(ByteView file);

} // namespace taureon::herschel
