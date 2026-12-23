#pragma once
// Shared OpenSSL EVP SHA-256 file verification helper. Header-only; uses the
// already-linked OpenSSL::Crypto library with EVP_MD_CTX RAII cleanup.
#include <openssl/evp.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

namespace sound_crypto {

inline bool verify_sha256(const std::filesystem::path& path,
                          uint64_t expected_bytes,
                          std::string_view expected_hex,
                          const std::atomic<bool>* cancel_flag = nullptr) {
    if (expected_hex.size() != 64) return false;
    if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) return false;

    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
    const auto actual_size = std::filesystem::file_size(path, ec);
    if (ec || actual_size != expected_bytes) return false;

    std::ifstream file(path, std::ios::binary);
    if (!file) return false;

    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1) return false;

    std::array<char, 65536> buf{};
    uint64_t total = 0;
    while ((!cancel_flag || !cancel_flag->load(std::memory_order_acquire)) &&
           (file.read(buf.data(), buf.size()) || file.gcount())) {
        const auto got = file.gcount();
        if (got <= 0) break;
        const auto chunk = static_cast<uint64_t>(got);
        if (chunk > expected_bytes - total) return false;
        total += chunk;
        if (EVP_DigestUpdate(ctx.get(), buf.data(), static_cast<size_t>(chunk)) != 1) return false;
    }

    if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) return false;
    if (file.bad() || !file.eof() || total != expected_bytes) return false;

    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    if (EVP_DigestFinal_ex(ctx.get(), digest, &len) != 1 || len != 32) return false;

    static constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(64);
    for (unsigned i = 0; i < len; ++i) {
        hex += digits[digest[i] >> 4];
        hex += digits[digest[i] & 15];
    }
    return hex == expected_hex;
}

} // namespace sound_crypto
