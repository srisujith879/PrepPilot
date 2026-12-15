#include "notify/email_sender.hpp"

#include <curl/curl.h>

#include <nlohmann/json.hpp>

#include "core/log.hpp"

namespace pp {
namespace {

size_t appendToString(char* data, size_t size, size_t count, void* out) {
  static_cast<std::string*>(out)->append(data, size * count);
  return size * count;
}

}  // namespace

bool BrevoEmailSender::send(const std::string& to, const std::string& subject, const std::string& text) {
  using nlohmann::json;
  const json body = {{"sender", {{"name", fromName_}, {"email", fromEmail_}}},
                     {"to", json::array({{{"email", to}}})},
                     {"subject", subject},
                     {"textContent", text}};
  const std::string payload = body.dump(-1, ' ', false, json::error_handler_t::replace);

  CURL* curl = curl_easy_init();
  if (!curl) return false;
  curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
  headers = curl_slist_append(headers, "Accept: application/json");
  headers = curl_slist_append(headers, ("api-key: " + apiKey_).c_str());
  std::string response;
  long status = 0;
  curl_easy_setopt(curl, CURLOPT_URL, "https://api.brevo.com/v3/smtp/email");
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
  curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(payload.size()));
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendToString);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);  // required when curl runs in threads
  const CURLcode code = curl_easy_perform(curl);
  if (code == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);

  if (status >= 200 && status < 300) return true;
  // Never log the recipient's code; the provider's error text is safe and explains most failures.
  log::warn("email was not sent", {{"status", status}, {"curl", curl_easy_strerror(code)},
                                   {"reply", response.substr(0, 300)}});
  return false;
}

}  // namespace pp
