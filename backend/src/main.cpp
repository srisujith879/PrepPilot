// Program entry point: read configuration, prepare the database, start the server.
#include <curl/curl.h>
#include <openssl/rand.h>

#include <cstdlib>
#include <ctime>

#include "auth/password_reset.hpp"
#include "db/seed.hpp"
#include "http/routes.hpp"

namespace {

std::string env(const char* name, const std::string& fallback) {
  const char* value = std::getenv(name);
  return value && *value ? value : fallback;
}

// Without JWT_SECRET we still run, using a random key (sessions end when the server restarts).
std::string randomSecret() {
  unsigned char bytes[32];
  if (RAND_bytes(bytes, sizeof bytes) != 1) throw std::runtime_error("random generator failed");
  static const char* hex = "0123456789abcdef";
  std::string out;
  for (auto b : bytes) {
    out += hex[b >> 4];
    out += hex[b & 15];
  }
  return out;
}

}  // namespace

int main() {
  using namespace pp;
  try {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    Database db(env("DB_PATH", "data/preppilot.db"));
    db.migrate(env("MIGRATIONS_DIR", "backend/migrations"));
    const int count = seedQuestions(db, env("SEED_FILE", "backend/seed/questions.json"));
    if (env("SEED_DEMO", "true") == "true") seedDemo(db, static_cast<std::int64_t>(std::time(nullptr)));

    std::string secret = env("JWT_SECRET", "");
    if (secret.empty()) {
      secret = randomSecret();
      log::warn("JWT_SECRET is not set; using a temporary one. Users are signed out on restart.");
    }
    TokenService tokens(secret, std::chrono::hours(12));

    AiConfig ai;
    ai.apiKey = env("AI_API_KEY", "");
    ai.baseUrl = env("AI_BASE_URL", ai.baseUrl);
    ai.model = env("AI_MODEL", ai.model);
    ai.fallbackModel = env("AI_FALLBACK_MODEL", ai.fallbackModel);
    const char* effort = std::getenv("AI_REASONING_EFFORT");
    if (effort) ai.reasoningEffort = effort;
    std::unique_ptr<FeedbackProvider> provider;
    if (!ai.apiKey.empty()) provider = std::make_unique<OpenAiCompatibleProvider>(ai);
    FeedbackService feedback(db, std::move(provider));
    feedback.recoverPending();
    RoomHub hub(db);

    // Password-reset email goes through Brevo's HTTPS API (Render's free plan blocks SMTP).
    std::shared_ptr<EmailSender> mailer;
    if (!env("BREVO_API_KEY", "").empty() && !env("EMAIL_FROM", "").empty())
      mailer = std::make_shared<BrevoEmailSender>(env("BREVO_API_KEY", ""), env("EMAIL_FROM", ""),
                                                  env("EMAIL_FROM_NAME", "PrepPilot"));
    else
      log::warn("BREVO_API_KEY or EMAIL_FROM is not set: password-reset emails cannot be sent.");
    PasswordResetService passwordReset(db, mailer);

    http::App app;
    app.loglevel(crow::LogLevel::Warning);
    auto& limits = app.get_middleware<http::RateLimit>();
    limits.general = std::make_shared<RateLimiter>(120, 4);       // burst 120, then 240 per minute
    limits.auth = std::make_shared<RateLimiter>(10, 10.0 / 60);   // 10 tries, then 10 per minute
    limits.reset = std::make_shared<RateLimiter>(5, 5.0 / 60);    // 5 tries, then 5 per minute
    limits.admin = std::make_shared<RateLimiter>(10, 10.0 / 60);  // guessing the key gets slow fast
    limits.proxyHops = std::stoi(env("PROXY_HOPS", "0"));

    http::registerRoutes(app, {db, tokens, feedback, hub, passwordReset, std::make_shared<RateLimiter>(10, 0.2), env("ADMIN_KEY", "")});
    http::registerStaticFiles(app, env("WEB_DIR", "frontend/dist"), env("OPENAPI_FILE", "docs/openapi.yaml"));

    const int port = std::stoi(env("PORT", "8090"));
    log::info("PrepPilot is starting", {{"port", port}, {"questions", count}, {"ai", feedback.providerName()},
                                        {"url", "http://localhost:" + std::to_string(port)}});
    app.websocket_max_payload(256 * 1024).port(static_cast<std::uint16_t>(port)).concurrency(8).run();
    curl_global_cleanup();
  } catch (const std::exception& e) {
    log::error("startup failed", {{"error", e.what()}});
    return 1;
  }
  return 0;
}
