#include "raggedy/qr/verification_qr.hpp"

#include "qrcodegen.hpp"
#include <exception>
#include <string>
#include <utility>

namespace raggedy::qr
{
    bool Matrix::dark(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        const auto index = static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x);
        return index < modules.size() && modules[index] != 0;
    }

    bool verification_qr(std::string_view verification_uri, Matrix& out)
    {
        out = {};
        if (verification_uri.size() > 512 || verification_uri.rfind("https://", 0) != 0
            || verification_uri.find('\0') != std::string_view::npos) return false;
        try
        {
            const auto code = qrcodegen::QrCode::encodeText(std::string(verification_uri).c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
            Matrix result;
            result.size = code.getSize();
            result.modules.reserve(static_cast<std::size_t>(result.size) * static_cast<std::size_t>(result.size));
            for (int y = 0; y < result.size; ++y)
                for (int x = 0; x < result.size; ++x)
                    result.modules.push_back(code.getModule(x, y) ? 1 : 0);
            out = std::move(result);
            return true;
        }
        catch (const std::exception&)
        {
            return false;
        }
    }
}
