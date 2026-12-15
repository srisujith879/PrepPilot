// Sends plain-text email. The interface lets tests use a fake instead of the network.
#pragma once
#include <memory>
#include <string>

namespace pp {

class EmailSender {
 public:
  virtual ~EmailSender() = default;
  // Returns false when the provider refused or could not be reached.
  virtual bool send(const std::string& to, const std::string& subject, const std::string& text) = 0;
};

// Sends through Brevo's HTTPS API. Render's free plan blocks SMTP, so we use HTTPS instead.
class BrevoEmailSender : public EmailSender {
 public:
  BrevoEmailSender(std::string apiKey, std::string fromEmail, std::string fromName)
      : apiKey_(std::move(apiKey)), fromEmail_(std::move(fromEmail)), fromName_(std::move(fromName)) {}
  bool send(const std::string& to, const std::string& subject, const std::string& text) override;

 private:
  std::string apiKey_, fromEmail_, fromName_;
};

}  // namespace pp
