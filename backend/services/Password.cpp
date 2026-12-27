#ifdef _WIN32
#define _CRT_RAND_S  // makes rand_s available in stdlib.h
#endif
#include <stdlib.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "Password.h"

#include <cstring>
#include <memory>
#include <stdexcept>

#include "../third_party/monocypher/monocypher.h"

namespace {

// Fills the memory with random bytes from the operating system.
// Not rand() or mt19937: their next values can be worked out from earlier ones.
void fillRandom(std::uint8_t* bytes, std::size_t count) {
#ifdef _WIN32
    for (std::size_t i = 0; i < count; ++i) {
        unsigned int value = 0;
        if (rand_s(&value) != 0) throw std::runtime_error("the system gave no random numbers");
        bytes[i] = static_cast<std::uint8_t>(value);
    }
#else
    if (getentropy(bytes, count) != 0) throw std::runtime_error("the system gave no random numbers");
#endif
}

void argon2id(const std::string& password, const std::uint8_t (&salt)[16], std::uint8_t (&hash)[32]) {
    crypto_argon2_config config;
    config.algorithm = CRYPTO_ARGON2_ID;
    config.nb_blocks = 19 * 1024;  // of 1 KB. 19 MB and 2 passes is the minimum that OWASP recommends.
    config.nb_passes = 2;
    config.nb_lanes = 1;

    crypto_argon2_inputs inputs;
    inputs.pass = reinterpret_cast<const std::uint8_t*>(password.data());
    inputs.pass_size = static_cast<std::uint32_t>(password.size());
    inputs.salt = salt;
    inputs.salt_size = sizeof(salt);

    std::unique_ptr<std::uint64_t[]> memory(new std::uint64_t[config.nb_blocks * 128]);
    crypto_argon2(hash, sizeof(hash), memory.get(), config, inputs, crypto_argon2_no_extras);
}

}  // namespace

PasswordHash hashPassword(const std::string& password) {
    PasswordHash result;
    fillRandom(result.salt, sizeof(result.salt));
    argon2id(password, result.salt, result.hash);
    return result;
}

bool passwordMatches(const std::string& password, const PasswordHash& stored) {
    std::uint8_t hash[32];
    argon2id(password, stored.salt, hash);
    // Always compares all 32 bytes, so the time does not show how many were right.
    return crypto_verify32(hash, stored.hash) == 0;
}

std::string randomToken(std::size_t bytes) {
    const char* digits = "0123456789abcdef";
    std::string token;
    for (std::size_t i = 0; i < bytes; ++i) {
        std::uint8_t byte;
        fillRandom(&byte, 1);
        token += digits[byte >> 4];
        token += digits[byte & 15];
    }
    return token;
}
