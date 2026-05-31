#pragma once

#include <string>

// Минимальная файловая подсистема вместо std::filesystem.
// Для Linux/macOS использует POSIX-вызовы, которые легко объяснить на защите.
namespace ManualFileSystem {
    bool exists(const std::string& path);
    bool isDirectory(const std::string& path);
    bool createDirectories(const std::string& path);
    bool removeFile(const std::string& path);
    bool removeAll(const std::string& path);

    class DirectoryReader {
    public:
        explicit DirectoryReader(const std::string& path);
        ~DirectoryReader();

        bool isOpen() const;
        bool next(std::string& name, bool& directory);

    private:
        void* dirHandle;
        std::string basePath;
    };
}
