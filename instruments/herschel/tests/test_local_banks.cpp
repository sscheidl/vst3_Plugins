// Optional test with real dumps that must not be in this repository. It reads
//   HERSCHEL_TEST_SYX   one .syx file or a folder with several
// and is skipped when the variable is not set. Prints counts, never patch contents.
#include "check.h"
#include "patch.h"
#include "syx_file.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace taureon::herschel;

namespace {

constexpr int kSkipped = 77;

void TestFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    const Bytes file{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    CHECK(!file.empty());
    const SyxContent content = ParseSyx(file);
    for(const std::string& problem : content.problems)
        std::printf("  %s\n", problem.c_str());
    CHECK(content.problems.empty());

    std::size_t patches = 0, old_patches = 0, named = 0, out_of_range = 0;
    Bytes rebuilt;
    for(const DumpObject& object : content.objects) {
        const Bytes dump = BuildDump(object);
        rebuilt.insert(rebuilt.end(), dump.begin(), dump.end());
        if(Classify(object) != ObjectKind::kPatch)
            continue;
        const auto patch = Patch::FromBytes(object.data);
        CHECK(patch);
        ++patches;
        old_patches += patch->layout() == PatchLayout::kOld;
        named += !patch->Name().empty();
        for(const Field& field : PatchFields()) {
            const auto value = patch->Get(field);
            out_of_range += patch->Has(field) && (value < field.minimum || value > field.maximum);
        }
    }
    const std::string file_name = path.filename().string();
    std::printf("%s: %zu objects, %zu patches (%zu old layout), %zu named, "
                "%zu values out of range, rebuilt %s\n",
                file_name.c_str(), content.objects.size(), patches, old_patches, named,
                out_of_range, rebuilt == file ? "identical" : "different");
    CHECK(patches > 0 && named == patches && out_of_range == 0);
}

} // namespace

int main() {
    char* value = nullptr;
    std::size_t size = 0;
    if(_dupenv_s(&value, &size, "HERSCHEL_TEST_SYX") != 0 || !value || !*value) {
        std::printf("HERSCHEL_TEST_SYX is not set: skipped\n");
        return kSkipped;
    }
    const std::filesystem::path path(value);
    std::free(value);
    if(!std::filesystem::exists(path)) {
        std::printf("HERSCHEL_TEST_SYX names nothing that exists: skipped\n");
        return kSkipped;
    }
    if(!std::filesystem::is_directory(path)) {
        TestFile(path);
        return 0;
    }
    int files = 0;
    for(const auto& entry : std::filesystem::directory_iterator(path))
        if(entry.is_regular_file() && entry.path().extension() == ".syx") {
            TestFile(entry.path());
            ++files;
        }
    CHECK(files > 0);
}
