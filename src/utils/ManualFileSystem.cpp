#include "utils/ManualFileSystem.h"

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ManualFileSystem {

static std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a[a.size() - 1] == '/') return a + b;
    return a + "/" + b;
}

bool exists(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0;
}

bool isDirectory(const std::string& path) {
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISDIR(st.st_mode);
}

bool createDirectories(const std::string& path) {
    if (path.empty()) return false;
    if (isDirectory(path)) return true;

    std::string current;
    for (std::size_t i = 0; i < path.size(); ++i) {
        char ch = path[i];
        current += ch;
        if (ch != '/' && i + 1 != path.size()) continue;
        if (current == "/") continue;
        if (current.size() > 1 && current[current.size() - 1] == '/') {
            current.erase(current.size() - 1);
        }
        if (!current.empty() && !isDirectory(current)) {
            if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) return false;
        }
        if (i + 1 != path.size() && !current.empty() && current[current.size() - 1] != '/') current += '/';
    }
    return isDirectory(path);
}

bool removeFile(const std::string& path) {
    return unlink(path.c_str()) == 0 || errno == ENOENT;
}

bool removeAll(const std::string& path) {
    if (!exists(path)) return true;
    if (!isDirectory(path)) return removeFile(path);

    DirectoryReader reader(path);
    if (!reader.isOpen()) return false;

    std::string name;
    bool directory = false;
    while (reader.next(name, directory)) {
        std::string child = joinPath(path, name);
        if (directory) {
            if (!removeAll(child)) return false;
        } else {
            if (!removeFile(child)) return false;
        }
    }
    return rmdir(path.c_str()) == 0;
}

DirectoryReader::DirectoryReader(const std::string& path)
    : dirHandle(nullptr), basePath(path) {
    dirHandle = static_cast<void*>(opendir(path.c_str()));
}

DirectoryReader::~DirectoryReader() {
    if (dirHandle) {
        closedir(static_cast<DIR*>(dirHandle));
        dirHandle = nullptr;
    }
}

bool DirectoryReader::isOpen() const {
    return dirHandle != nullptr;
}

bool DirectoryReader::next(std::string& name, bool& directory) {
    if (!dirHandle) return false;

    DIR* d = static_cast<DIR*>(dirHandle);
    while (true) {
        dirent* entry = readdir(d);
        if (!entry) return false;

        name = entry->d_name;
        if (name == "." || name == "..") continue;

        std::string full = joinPath(basePath, name);
        directory = isDirectory(full);
        return true;
    }
}

} // namespace ManualFileSystem
