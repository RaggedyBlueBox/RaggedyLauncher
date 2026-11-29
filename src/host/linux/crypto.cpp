#include "raggedy/host/linux/crypto.hpp"

#include <openssl/evp.h>

namespace raggedy::host::linux_host
{
    namespace
    {
        std::string digest(const std::vector<std::byte>& bytes, const EVP_MD* algorithm)
        {
            unsigned char result[EVP_MAX_MD_SIZE]{};
            unsigned int length = 0;
            if (!algorithm || EVP_Digest(bytes.data(), bytes.size(), result, &length, algorithm, nullptr) != 1) return {};
            constexpr char hex[] = "0123456789abcdef";
            std::string output;
            output.reserve(length * 2);
            for (unsigned int i = 0; i < length; ++i)
            {
                output.push_back(hex[result[i] >> 4]);
                output.push_back(hex[result[i] & 15]);
            }
            return output;
        }
    }

    std::string Crypto::sha256_hex(const std::vector<std::byte>& bytes) { return digest(bytes, EVP_sha256()); }
    std::string Crypto::sha512_hex(const std::vector<std::byte>& bytes) { return digest(bytes, EVP_sha512()); }
}
