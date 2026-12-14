// Argon2id password hashing. Only the encoded hash (which includes the salt) is stored.
#pragma once
#include <string>

namespace pp {
std::string hashPassword(const std::string& password);
bool verifyPassword(const std::string& password, const std::string& encodedHash);
}  // namespace pp
