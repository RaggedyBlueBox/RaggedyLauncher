#include "raggedy/host/linux/process_runner.hpp"

#include <cassert>
#include <string>

int main()
{
    raggedy::host::linux_host::ProcessRunner runner;
    std::string output;
    assert(runner.run({"/usr/bin/true"}, output) == 0);
    assert(runner.run({"/usr/bin/false"}, output) != 0);
    assert(runner.run({"/not/a/real/program", "private-token"}, output) != 0);
    assert(output.find("private-token") == std::string::npos);
    assert(runner.run({"/usr/bin/true", std::string("a\0b", 3)}, output) != 0);
}
