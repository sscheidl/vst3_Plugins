#pragma once

#include "patch.h"
#include "syx_file.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace taureon::herschel {

// What the window shows: the objects of the last dump or file, one of them selected.
class Document {
  public:
    // One line of the selection list. A program appears twice, once for each layer.
    struct Entry {
        std::size_t object = 0;
        bool lower = false;
        std::string label;
    };

    void Replace(std::vector<DumpObject> objects, std::string origin);
    void Append(DumpObject object);
    bool Select(std::size_t entry);

    bool empty() const { return objects_.empty(); }
    const std::vector<DumpObject>& objects() const { return objects_; }
    const std::vector<Entry>& entries() const { return entries_; }
    std::size_t selected() const { return selected_; }
    const std::string& origin() const { return origin_; } // e.g. "from the synth"

    const DumpObject* CurrentObject() const;
    // The selected patch; nothing if the object is no patch this version can show.
    std::optional<Patch> CurrentPatch() const;

    // The selected object, or all of them, as SysEx. Received bytes come back unchanged.
    Bytes CurrentDump() const;
    Bytes AllDumps() const;

  private:
    void AddEntries(std::size_t object);

    std::vector<DumpObject> objects_;
    std::vector<Entry> entries_;
    std::size_t selected_ = 0;
    std::string origin_;
};

// Reads a .syx file. On failure `error` says why and the result is empty; if only some
// objects are damaged, the others are returned and `error` names the problem.
std::vector<DumpObject> LoadSyxFile(const std::filesystem::path& path, std::string& error);
// Writes next to the target first, so a failed write leaves an old file untouched.
bool SaveSyxFile(const std::filesystem::path& path, ByteView bytes, std::string& error);

std::filesystem::path PathFromUtf8(const std::string& text);
std::string FileNameUtf8(const std::filesystem::path& path);

} // namespace taureon::herschel
