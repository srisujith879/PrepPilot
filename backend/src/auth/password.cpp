#include "auth/password.hpp"

#include <argon2.h>
#include <openssl/rand.h>

#include <stdexcept>
#include <vector>

namespace pp {

std::string hashPassword(const std::string& password) {
  // OWASP's minimum recommendation for Argon2id: 19 MiB memory, 2 passes, 1 lane.
  constexpr uint32_t kPasses = 2, kMemoryKiB = 19456, kLanes = 1;
  constexpr size_t kSaltBytes = 16, kHashBytes = 32;
  unsigned char salt[kSaltBytes];
  if (RAND_bytes(salt, kSaltBytes) != 1) throw std::runtime_error("random generator failed");
  std::vector<char> encoded(argon2_encodedlen(kPasses, kMemoryKiB, kLanes, kSaltBytes, kHashBytes, Argon2_id));
  const int code = argon2id_hash_encoded(kPasses, kMemoryKiB, kLanes, password.data(), password.size(), salt,
                                         kSaltBytes, kHashBytes, encoded.data(), encoded.size());
  if (code != ARGON2_OK) throw std::runtime_error(argon2_error_message(code));
  return encoded.data();
}

bool verifyPassword(const std::string& password, const std::string& encodedHash) {
  return argon2id_verify(encodedHash.c_str(), password.data(), password.size()) == ARGON2_OK;
}

}  // namespace pp
