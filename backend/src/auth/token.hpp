// JWT access tokens signed with HMAC-SHA256.
#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace pp {

class TokenService {
 public:
  TokenService(std::string secret, std::chrono::seconds lifetime);
  std::string issue(std::int64_t userId) const;
  // Returns the user id only if the signature, issuer and expiry are all valid.
  std::optional<std::int64_t> verify(const std::string& token) const;

 private:
  std::string secret_;
  std::chrono::seconds lifetime_;
};

}  // namespace pp
