// Shared HTTP helpers and middleware.
#pragma once
#include <crow.h>

#include <atomic>
#include <chrono>

#include "core/log.hpp"
#include "core/models.hpp"
#include "core/rate_limiter.hpp"
#include "core/validation.hpp"

namespace pp::http {

// Thrown anywhere inside a handler; turned into a JSON error with the right status.
struct ApiError : std::runtime_error {
  ApiError(int status, std::string code, const std::string& message, FieldErrors fields = {})
      : std::runtime_error(message), status(status), code(std::move(code)), fields(std::move(fields)) {}
  int status;
  std::string code;
  FieldErrors fields;
};

inline crow::response reply(int status, const json& body) {
  crow::response res(status, body.dump(-1, ' ', false, json::error_handler_t::replace));
  res.set_header("Content-Type", "application/json; charset=utf-8");
  res.set_header("Cache-Control", "no-store");
  return res;
}

inline crow::response errorReply(int status, const std::string& code, const std::string& message,
                                 const FieldErrors& fields = {}) {
  json error = {{"code", code}, {"message", message}};
  if (!fields.empty()) error["fields"] = fields;
  return reply(status, {{"error", error}});
}

template <typename Handler>
crow::response guard(Handler&& handler) {
  try {
    return handler();
  } catch (const ApiError& e) {
    return errorReply(e.status, e.code, e.what(), e.fields);
  } catch (const std::exception& e) {
    log::error("unhandled error", {{"error", e.what()}});
    return errorReply(500, "internal_error", "Something went wrong on our side.");
  }
}

// Behind reverse proxies every request comes from the proxy. Each trusted proxy appends
// one X-Forwarded-For entry, so the client is `hops` entries from the end. Anything
// further left was sent by the client and can be faked. 0 hops = ignore the header.
inline std::string clientIp(const crow::request& req, int hops) {
  if (hops > 0) {
    std::string rest = req.get_header_value("X-Forwarded-For");
    for (int i = 1; i < hops && rest.rfind(',') != std::string::npos; ++i) rest.erase(rest.rfind(','));
    if (!rest.empty()) return trim(rest.substr(rest.rfind(',') + 1));
  }
  return req.remote_ip_address;
}

struct RequestLog {
  struct context {
    std::chrono::steady_clock::time_point start;
  };
  void before_handle(crow::request&, crow::response&, context& ctx) { ctx.start = std::chrono::steady_clock::now(); }
  void after_handle(crow::request& req, crow::response& res, context& ctx) {
    const auto ms = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - ctx.start)
                        .count() / 1000.0;
    if (req.url == "/api/health") return;
    log::info("request", {{"method", crow::method_name(req.method)}, {"path", req.url}, {"status", res.code},
                          {"ms", ms}, {"ip", req.remote_ip_address}, {"forwardedFor", req.get_header_value("X-Forwarded-For")}});
  }
};

struct SecurityHeaders {
  struct context {};
  void before_handle(crow::request&, crow::response&, context&) {}
  void after_handle(crow::request&, crow::response& res, context&) {
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("X-Frame-Options", "DENY");
    res.set_header("Referrer-Policy", "no-referrer");
    res.set_header("Content-Security-Policy",
                   "default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; "
                   "font-src 'self'; connect-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'none'");
  }
};

struct RateLimit {
  struct context {};
  std::shared_ptr<RateLimiter> general, auth, reset, admin;
  int proxyHops = 0;

  void before_handle(crow::request& req, crow::response& res, context&) {
    if (req.url.rfind("/api/", 0) != 0 || req.url == "/api/health") return;
    const bool isAuth = req.url == "/api/auth/login" || req.url == "/api/auth/register";
    // Reset and admin requests have their own small budget: each can send an email or test a secret.
    const bool isReset = req.url == "/api/auth/forgot-password" || req.url == "/api/auth/reset-password";
    auto& limiter = req.url == "/api/admin/users" ? admin : isReset ? reset : isAuth ? auth : general;
    if (limiter && !limiter->allow(clientIp(req, proxyHops))) {
      res = errorReply(429, "rate_limited", "Too many requests. Wait a moment and try again.");
      res.set_header("Retry-After", "10");
      res.end();
    }
  }
  void after_handle(crow::request&, crow::response&, context&) {}
};

using App = crow::App<RequestLog, SecurityHeaders, RateLimit>;

}  // namespace pp::http
