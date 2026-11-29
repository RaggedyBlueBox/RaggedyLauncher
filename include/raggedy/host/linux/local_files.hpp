#pragma once

#include "raggedy/platform/interfaces.hpp"

#include <string>

namespace raggedy::host::linux_host
{
    // All caller-supplied paths are relative to the selected root. Symlinks
    // are not followed when accessing files or creating subdirectories.
    class LocalFiles final : public platform::IFileSystem
    {
    public:
        explicit LocalFiles(std::string root);
        bool read_text(const std::string& path, std::string& out) override;
        bool write_text(const std::string& path, const std::string& text) override;
        bool write_bytes(const std::string& path, const std::vector<std::byte>& bytes) override;
        bool exists(const std::string& path) override;
        bool create_directories(const std::string& path) override;
    private:
        std::string root_;
    };
}
