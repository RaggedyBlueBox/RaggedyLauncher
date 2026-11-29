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

    // Encodes the exact HTTPS verification URI returned by Microsoft. The user
    // enters the separately displayed device code; no URL is fabricated.
    bool verification_qr(std::string_view verification_uri, Matrix& out);
}
