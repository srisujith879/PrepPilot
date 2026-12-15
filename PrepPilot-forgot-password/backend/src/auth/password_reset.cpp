#include "auth/password_reset.hpp"

#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <cstdio>
#include <thread>

#include "auth/password.hpp"
#include "core/log.hpp"

namespace pp {
namespace {

// Uniform 6-digit code from a cryptographic source. Values above the last full block are
// rejected so every code is equally likely.
std::string randomCode() {
  constexpr std::uint32_t limit = 4294000000u;  // largest multiple of 1,000,000 below 2^32
  std::uint32_t value = 0;
  do {
    if (RAND_bytes(reinterpret_cast<unsigned char*>(&value), sizeof value) != 1)
      throw std::runtime_error("random generator failed");
  } while (value >= limit);
  char out[8];
  std::snprintf(out, sizeof out, "%06u", value % 1000000u);
  return out;
}

std::string hashCode(std::int64_t userId, const std::string& code) {
  const std::string input = std::to_string(userId) + ":" + code;
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(input.data()), input.size(), digest);
  static const char* hex = "0123456789abcdef";
  std::string out;
  for (unsigned char b : digest) {
    out += hex[b >> 4];
    out += hex[b & 15];
  }
  return out;
}

}  // namespace

void PasswordResetService::request(const std::string& email, std::int64_t now) {
  const auto user = Users(db_).byEmail(email);
  if (!user) return;

  std::string code;
  {
    Transaction tx(db_);
    PasswordResets resets(db_);
    if (const auto existing = resets.forUser(user->id); existing && now - existing->createdAt < kCooldownSeconds)
      return;  // a code was sent a moment ago
    code = randomCode();
    resets.replace(user->id, hashCode(user->id, code), now + kCodeSeconds, now);
    tx.commit();
  }

  if (!sender_) {
    log::warn("password reset requested but email is not configured (set BREVO_API_KEY and EMAIL_FROM)");
    return;
  }
  const std::string text = "Your PrepPilot password reset code is " + code + ".\n\nIt expires in 10 minutes and "
                           "works once. If you did not ask for this, you can ignore this email.";
  auto send = [sender = sender_, to = user->email, text] {
    try {
      sender->send(to, "Your PrepPilot password reset code", text);
    } catch (const std::exception& e) {
      log::warn("email was not sent", {{"error", e.what()}});
    }
  };
  if (async_) std::thread(send).detach();
  else send();
}

PasswordResetService::Result PasswordResetService::confirm(const std::string& email, const std::string& code,
                                                           const std::string& newPassword, std::int64_t now) {
  Transaction tx(db_);
  const auto user = Users(db_).byEmail(email);
  if (!user) return Result::Invalid;
  PasswordResets resets(db_);
  const auto reset = resets.forUser(user->id);
  if (!reset || now >= reset->expiresAt || reset->attempts >= kMaxAttempts) return Result::Invalid;

  // Count the try first, so a failed or interrupted check can never be retried for free.
  resets.addAttempt(reset->id);
  tx.commit();

  const std::string expected = reset->codeHash, actual = hashCode(user->id, code);
  if (expected.size() != actual.size() || CRYPTO_memcmp(expected.data(), actual.data(), expected.size()) != 0)
    return Result::Invalid;

  Transaction update(db_);
  Users(db_).setPassword(user->id, hashPassword(newPassword));
  resets.removeForUser(user->id);  // the code works once
  update.commit();
  return Result::Ok;
}

}  // namespace pp
