// Registers every REST and WebSocket endpoint.
#pragma once
#include <memory>

#include "ai/feedback_service.hpp"
#include "auth/password_reset.hpp"
#include "auth/token.hpp"
#include "http/common.hpp"
#include "rooms/hub.hpp"

namespace pp::http {

struct Services {
  Database& db;
  TokenService& tokens;
  FeedbackService& feedback;
  RoomHub& hub;
  PasswordResetService& passwordReset;
  std::shared_ptr<RateLimiter> attemptLimiter;
  std::string adminKey;  // empty = admin list switched off
};

void registerRoutes(App& app, Services services);
void registerStaticFiles(App& app, const std::string& webDir, const std::string& openApiFile);

}  // namespace pp::http
