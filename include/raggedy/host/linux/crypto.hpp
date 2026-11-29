#pragma once

#include "raggedy/platform/interfaces.hpp"

namespace raggedy::host::linux_host
{
    class Crypto final : public platform::ICrypto
    {
    public:
        std::string sha256_hex(const std::vector<std::byte>& bytes) override;
        std::string sha512_hex(const std::vector<std::byte>& bytes) override;
    };
}
