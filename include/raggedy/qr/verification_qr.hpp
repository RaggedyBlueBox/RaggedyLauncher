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

    // Encode the verification URI returned by Microsoft; the user enters the code.
    bool verification_qr(std::string_view verification_uri, std::string_view user_code, Matrix& out);
}
