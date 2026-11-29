#include "raggedy/host/linux/local_files.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unistd.h>

int main()
{
    char root[] = "/tmp/raggedy-files-test-XXXXXX";
    char outside[] = "/tmp/raggedy-files-outside-XXXXXX";
    assert(mkdtemp(root) && mkdtemp(outside));
    raggedy::host::linux_host::LocalFiles files(root);
    assert(files.write_text("profiles/My Pack/config.txt", "hello"));
    std::string value;
    assert(files.read_text("profiles/My Pack/config.txt", value) && value == "hello");
    assert(files.write_text("profiles/My Pack/config.txt", "changed"));
    assert(files.read_text("profiles/My Pack/config.txt", value) && value == "changed");
    assert(files.exists("profiles/My Pack/config.txt"));
    assert(!files.write_text("../escape", "bad"));
    assert(symlink(outside, (std::string(root) + "/link").c_str()) == 0);
    assert(!files.write_text("link/escape.txt", "bad"));
    assert(!std::filesystem::exists(std::string(outside) + "/escape.txt"));
    std::filesystem::remove_all(root);
    std::filesystem::remove_all(outside);
}
