#pragma once

// The page does the encryption and the hash, with the @noble libraries. In the tests and on a board,
// TF-PSA-Crypto does.
#include <cstdint>

#include "device_kit/sealed_message.hpp"

#define FROM_PAGE(name) __attribute__((import_module("crypto"), import_name(#name)))

extern "C" {
FROM_PAGE(sha256) bool sha256(const std::uint8_t* data, std::uint32_t size, std::uint8_t* out);
FROM_PAGE(aes_gcm)
bool aes_gcm(int open, const std::uint8_t* key, const std::uint8_t* nonce,
             const std::uint8_t* extra, std::uint32_t extra_size, const std::uint8_t* in,
             std::uint32_t size, std::uint8_t* out);
}

inline bool Hash(const std::uint8_t* data, std::size_t size, device_kit::Digest& out) {
    return sha256(data, size, out.data());
}

inline constexpr device_kit::Aes256Gcm kCipher{
    [](const device_kit::RadioKey& key, const device_kit::Nonce& nonce, const std::uint8_t* extra,
       std::size_t extra_size, const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
        return aes_gcm(0, key.data(), nonce.data(), extra, extra_size, in, size, out);
    },
    [](const device_kit::RadioKey& key, const device_kit::Nonce& nonce, const std::uint8_t* extra,
       std::size_t extra_size, const std::uint8_t* in, std::size_t size, std::uint8_t* out) {
        return aes_gcm(1, key.data(), nonce.data(), extra, extra_size, in, size, out);
    }};
