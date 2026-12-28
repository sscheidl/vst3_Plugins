#include "document.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace taureon::herschel {

void Document::AddEntries(std::size_t index) {
    const DumpObject& object = objects_[index];
    const auto label = [&](const std::string& title, const std::string& patch_name) {
        return patch_name.empty() ? title : title + "  " + patch_name;
    };
    const std::string title =
        object.name.starts_with("PatchX ") ? object.name.substr(7) : object.name;
    switch(Classify(object)) {
        case ObjectKind::kPatch:
            entries_.push_back({index, false, label(title, Patch::FromBytes(object.data)->Name())});
            break;
        case ObjectKind::kProgram: {
            const auto program = Program::FromBytes(object.data);
            entries_.push_back({index, false, label(title + ", upper", program->upper.Name())});
            entries_.push_back({index, true, label(title + ", lower", program->lower.Name())});
            break;
        }
        case ObjectKind::kOther: entries_.push_back({index, false, label(title, {})}); break;
    }
}

void Document::Replace(std::vector<DumpObject> objects, std::string origin) {
    objects_ = std::move(objects);
    entries_.clear();
    selected_ = 0;
    origin_ = std::move(origin);
    for(std::size_t i = 0; i < objects_.size(); ++i)
        AddEntries(i);
}

void Document::Append(DumpObject object) {
    if(objects_.size() >= kMaxObjects)
        return;
    objects_.push_back(std::move(object));
    AddEntries(objects_.size() - 1);
}

bool Document::Select(std::size_t entry) {
    if(entry >= entries_.size() || entry == selected_)
        return false;
    selected_ = entry;
    return true;
}

const DumpObject* Document::CurrentObject() const {
    return entries_.empty() ? nullptr : &objects_[entries_[selected_].object];
}

std::optional<Patch> Document::CurrentPatch() const {
    const DumpObject* object = CurrentObject();
    if(!object)
        return std::nullopt;
    switch(Classify(*object)) {
        case ObjectKind::kPatch: return Patch::FromBytes(object->data);
        case ObjectKind::kProgram: {
            const auto program = Program::FromBytes(object->data);
            return entries_[selected_].lower ? program->lower : program->upper;
        }
        case ObjectKind::kOther: break;
    }
    return std::nullopt;
}

Bytes Document::CurrentDump() const {
    const DumpObject* object = CurrentObject();
    if(!object)
        return {};
    return object->raw.empty() ? BuildDump(*object) : object->raw;
}

Bytes Document::AllDumps() const {
    Bytes all;
    for(const DumpObject& object : objects_) {
        const Bytes one = object.raw.empty() ? BuildDump(object) : object.raw;
        all.insert(all.end(), one.begin(), one.end());
    }
    return all;
}

std::vector<DumpObject> LoadSyxFile(const std::filesystem::path& path, std::string& error) {
    error.clear();
    std::error_code code;
    const auto size = std::filesystem::file_size(path, code);
    if(code) {
        error = "The file cannot be read.";
        return {};
    }
    if(size > kMaxSyxFileSize) {
        error = "The file is too large for a UB-Xa D dump.";
        return {};
    }
    std::ifstream file(path, std::ios::binary);
    const Bytes bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if(!file || bytes.size() != size) {
        error = "The file cannot be read.";
        return {};
    }
    SyxContent content = ParseSyx(bytes);
    if(!content.problems.empty())
        error = std::to_string(content.problems.size()) + " damaged: " + content.problems.front();
    else if(content.objects.empty())
        error = "The file contains no UB-Xa dump.";
    return std::move(content.objects);
}

bool SaveSyxFile(const std::filesystem::path& path, ByteView bytes, std::string& error) {
    error.clear();
    std::filesystem::path temporary = path;
    temporary += ".part";
    std::error_code code;
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
        file.close();
        if(!file) {
            std::filesystem::remove(temporary, code);
            error = "The file cannot be written.";
            return false;
        }
    }
    std::filesystem::rename(temporary, path, code); // replaces an existing file
    if(code) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        error = "The file cannot be written.";
        return false;
    }
    return true;
}

std::filesystem::path PathFromUtf8(const std::string& text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string FileNameUtf8(const std::filesystem::path& path) {
    const std::u8string name = path.filename().u8string();
    return {name.begin(), name.end()};
}

} // namespace taureon::herschel
