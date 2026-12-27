#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// What is stored instead of the password. Same sizes as in UserRecord.
struct PasswordHash {
    std::uint8_t salt[16] = {};
    std::uint8_t hash[32] = {};
};

// Hashes a password with Argon2id and a new random salt, so equal passwords get different hashes.
// It is slow and needs 19 MB of memory on purpose: that makes guessing stolen hashes expensive.
// Never call it while holding a lock, because everybody else would have to wait.
PasswordHash hashPassword(const std::string& password);

// Hashes the password with the stored salt and compares the results. As slow as hashPassword.
bool passwordMatches(const std::string& password, const PasswordHash& stored);

// Random hex text from the operating system that nobody can guess, for example a session token.
std::string randomToken(std::size_t bytes);
