#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace raggedy::qr
{
    struct Matrix
    {
        int size = 0;
        std::vector<std::uint8_t> modules;
        bool dark(int x, int y) const;
    };

    // Try Microsoft's link with the short code; users can enter it manually if it fails.
    bool verification_qr(std::string_view verification_uri, std::string_view user_code, Matrix& out);
}
