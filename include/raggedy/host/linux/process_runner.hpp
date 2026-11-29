#pragma once

#include "raggedy/platform/interfaces.hpp"

namespace raggedy::host::linux_host
{
    // Starts an explicitly selected executable without a shell. Authentication
    // and ownership checks remain the responsibility of GameSession.
    class ProcessRunner final : public platform::IProcessRunner
    {
    public:
        int run(const std::vector<std::string>& arguments, std::string& output) override;
    };
}
