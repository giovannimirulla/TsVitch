#include "utils/file_helper.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace tsvitch {

bool writeFileSafely(const std::string& path, const std::string& data) {
    std::error_code ec;
    std::filesystem::path target(path);
    if (target.has_parent_path()) std::filesystem::create_directories(target.parent_path(), ec);

    const std::string temporary = path + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) {
            std::remove(temporary.c_str());
            return false;
        }
    }
    // The Switch SD card file system does not replace an existing file on rename
    std::remove(path.c_str());
    return std::rename(temporary.c_str(), path.c_str()) == 0;
}

bool readFile(const std::string& path, std::string& data) {
    for (const std::string& candidate : {path, path + ".tmp"}) {
        std::ifstream in(candidate, std::ios::binary);
        if (!in) continue;
        data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return !in.bad();
    }
    return false;
}

}  // namespace tsvitch
