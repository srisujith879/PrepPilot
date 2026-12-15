// "Forgot password" by emailed 6-digit code. Codes expire, work once and allow few wrong tries.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "db/repositories.hpp"
#include "notify/email_sender.hpp"

namespace pp {

class PasswordResetService {
 public:
  static constexpr int kCodeSeconds = 10 * 60;
  static constexpr int kMaxAttempts = 5;
  static constexpr int kCooldownSeconds = 60;  // minimum gap between two codes for one account

  // `sender` may be null (email not configured). `async` sends mail on a background thread so the
  // response time does not reveal whether the account exists. Tests pass false.
  PasswordResetService(Database& db, std::shared_ptr<EmailSender> sender, bool async = true)
      : db_(db), sender_(std::move(sender)), async_(async) {}

  bool emailConfigured() const { return sender_ != nullptr; }

  // Does nothing visible for unknown emails, so callers can answer the same way every time.
  void request(const std::string& email, std::int64_t now);

  enum class Result { Ok, Invalid };
  // Invalid covers every failure (no account, no code, wrong, used, expired, too many tries).
  Result confirm(const std::string& email, const std::string& code, const std::string& newPassword,
                 std::int64_t now);

 private:
  Database& db_;
  std::shared_ptr<EmailSender> sender_;
  bool async_;
};

}  // namespace pp
