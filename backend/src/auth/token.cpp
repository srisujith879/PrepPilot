#include "auth/token.hpp"

#include <jwt-cpp/traits/nlohmann-json/defaults.h>

#include <stdexcept>

namespace pp {

TokenService::TokenService(std::string secret, std::chrono::seconds lifetime)
    : secret_(std::move(secret)), lifetime_(lifetime) {
  if (secret_.size() < 32) throw std::invalid_argument("JWT_SECRET must be at least 32 characters");
}

std::string TokenService::issue(std::int64_t userId) const {
  const auto now = std::chrono::system_clock::now();
  return jwt::create()
      .set_issuer("preppilot")
      .set_subject(std::to_string(userId))
      .set_issued_at(now)
      .set_expires_at(now + lifetime_)
      .sign(jwt::algorithm::hs256{secret_});
}

std::optional<std::int64_t> TokenService::verify(const std::string& token) const {
  try {
    const auto decoded = jwt::decode(token);
    // Only HS256 is allowed, which blocks the "alg: none" and algorithm-swap attacks.
    jwt::verify().allow_algorithm(jwt::algorithm::hs256{secret_}).with_issuer("preppilot").verify(decoded);
    if (!decoded.has_expires_at()) return std::nullopt;
    return std::stoll(decoded.get_subject());
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

}  // namespace pp
