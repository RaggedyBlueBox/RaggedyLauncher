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

    // For Microsoft's link endpoint, include the short user code as an OTC
    // parameter. Keep the visible code available if the endpoint ignores it.
    bool verification_qr(std::string_view verification_uri, std::string_view user_code, Matrix& out);
}
