#include "raggedy/host/linux/process_runner.hpp"

#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
#include <vector>

extern char** environ;

namespace raggedy::host::linux_host
{
    int ProcessRunner::run(const std::vector<std::string>& arguments, std::string& output)
    {
        output.clear();
        if (arguments.empty() || arguments.front().empty())
        {
            output = "A Java executable is required.";
            return 1;
        }
        std::vector<char*> argv;
        argv.reserve(arguments.size() + 1);
        for (const auto& argument : arguments)
        {
            if (argument.find('\0') != std::string::npos)
            {
                output = "A launch argument is invalid.";
                return 1;
            }
            argv.push_back(const_cast<char*>(argument.c_str()));
        }
        argv.push_back(nullptr);
        pid_t pid = -1;
        if (posix_spawnp(&pid, arguments.front().c_str(), nullptr, nullptr, argv.data(), environ) != 0)
        {
            output = "The Java process could not be started.";
            return 1;
        }
        int status = 0;
        while (waitpid(pid, &status, 0) == -1)
        {
            if (errno != EINTR)
            {
                output = "The Java process could not be observed.";
                return 1;
            }
        }
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        if (WIFSIGNALED(status))
        {
            output = "The Java process terminated unexpectedly.";
            return 128 + WTERMSIG(status);
        }
        output = "The Java process did not finish normally.";
        return 1;
    }
}
