#include "raggedy/host/linux/local_files.hpp"

#include "raggedy/mods/mrpack_index.hpp"

#include <atomic>
#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace raggedy::host::linux_host
{
    namespace
    {
        constexpr std::size_t max_text_size = 32U * 1024U * 1024U;
        std::atomic<unsigned long long> sequence{0};
        struct Fd
        {
            int value = -1;
            explicit Fd(int v = -1) : value(v) {}
            ~Fd() { if (value >= 0) close(value); }
            Fd(const Fd&) = delete;
            Fd& operator=(const Fd&) = delete;
            Fd(Fd&& other) noexcept : value(other.value) { other.value = -1; }
            Fd& operator=(Fd&& other) noexcept
            {
                if (this != &other) { if (value >= 0) close(value); value = other.value; other.value = -1; }
                return *this;
            }
        };
        Fd directory(const std::string& root, const std::string& path, bool create)
        {
            Fd current(open(root.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW));
            if (current.value < 0) return Fd{};
            if (path.empty()) return current;
            if (!mods::valid_mrpack_path(path)) return Fd{};
            std::size_t start = 0;
            while (start < path.size())
            {
                const auto slash = path.find('/', start);
                const auto part = path.substr(start, slash == std::string::npos ? slash : slash - start);
                if (create && mkdirat(current.value, part.c_str(), 0700) != 0 && errno != EEXIST) return Fd{};
                Fd next(openat(current.value, part.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW));
                if (next.value < 0) return Fd{};
                current = std::move(next);
                if (slash == std::string::npos) break;
                start = slash + 1;
            }
            return current;
        }
        bool split(const std::string& path, std::string& parent, std::string& name)
        {
            if (!mods::valid_mrpack_path(path)) return false;
            const auto slash = path.rfind('/');
            parent = slash == std::string::npos ? "" : path.substr(0, slash);
            name = slash == std::string::npos ? path : path.substr(slash + 1);
            return true;
        }
        bool write_all(int fd, const std::byte* data, std::size_t size)
        {
            std::size_t offset = 0;
            while (offset < size)
            {
                const auto written = write(fd, data + offset, size - offset);
                if (written < 0 && errno == EINTR) continue;
                if (written <= 0) return false;
                offset += static_cast<std::size_t>(written);
            }
            return true;
        }
    }

    LocalFiles::LocalFiles(std::string root) : root_(std::move(root)) {}

    bool LocalFiles::read_text(const std::string& path, std::string& out)
    {
        out.clear();
        std::string parent, name;
        if (!split(path, parent, name)) return false;
        auto dir = directory(root_, parent, false);
        if (dir.value < 0) return false;
        Fd file(openat(dir.value, name.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
        struct stat st{};
        if (file.value < 0 || fstat(file.value, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0
            || static_cast<unsigned long long>(st.st_size) > max_text_size) return false;
        std::string result(static_cast<std::size_t>(st.st_size), '\0');
        std::size_t offset = 0;
        while (offset < result.size())
        {
            const auto n = read(file.value, result.data() + offset, result.size() - offset);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            offset += static_cast<std::size_t>(n);
        }
        out = std::move(result);
        return true;
    }

    bool LocalFiles::write_text(const std::string& path, const std::string& text)
    {
        const auto* begin = reinterpret_cast<const std::byte*>(text.data());
        return write_bytes(path, std::vector<std::byte>(begin, begin + text.size()));
    }

    bool LocalFiles::write_bytes(const std::string& path, const std::vector<std::byte>& bytes)
    {
        std::string parent, name;
        if (!split(path, parent, name)) return false;
        auto dir = directory(root_, parent, true);
        if (dir.value < 0) return false;
        const auto temp = ".raggedy-tmp-" + std::to_string(getpid()) + "-" + std::to_string(sequence.fetch_add(1));
        Fd file(openat(dir.value, temp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600));
        if (file.value < 0) return false;
        if (!write_all(file.value, bytes.data(), bytes.size()) || fsync(file.value) != 0
            || renameat(dir.value, temp.c_str(), dir.value, name.c_str()) != 0)
        {
            unlinkat(dir.value, temp.c_str(), 0);
            return false;
        }
        return true;
    }

    bool LocalFiles::exists(const std::string& path)
    {
        std::string parent, name;
        if (!split(path, parent, name)) return false;
        auto dir = directory(root_, parent, false);
        if (dir.value < 0) return false;
        struct stat st{};
        return fstatat(dir.value, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode);
    }

    bool LocalFiles::create_directories(const std::string& path)
    {
        return directory(root_, path, true).value >= 0;
    }
}
