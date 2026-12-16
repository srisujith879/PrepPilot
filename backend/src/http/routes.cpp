#include "http/routes.hpp"

#include <openssl/crypto.h>

#include <ctime>
#include <map>

#include "auth/password.hpp"
#include "core/analytics.hpp"
#include "db/repositories.hpp"

namespace pp::http {
namespace {

constexpr size_t kMaxBodyBytes = 64 * 1024;

json parseBody(const crow::request& req) {
  if (req.body.size() > kMaxBodyBytes) throw ApiError(413, "too_large", "The request body is too large.");
  json body = json::parse(req.body, nullptr, false);
  if (!body.is_object()) throw ApiError(400, "bad_json", "Send a JSON object.");
  return body;
}

std::string stringField(const json& body, const char* key) {
  if (!body.contains(key) || !body[key].is_string())
    throw ApiError(422, "validation_failed", "Check the highlighted fields.", {{key, "This field is required."}});
  return body[key];
}

User requireUser(const crow::request& req, const Services& s) {
  const std::string header = req.get_header_value("Authorization");
  if (header.rfind("Bearer ", 0) == 0) {
    if (auto id = s.tokens.verify(header.substr(7)))
      if (auto user = Users(s.db).byId(*id)) return *user;
  }
  throw ApiError(401, "unauthorized", "Sign in to continue.");
}

json userJson(const User& u) { return {{"id", u.id}, {"email", u.email}, {"name", u.name}}; }

// Never includes the correct option, rubric or reference answer: those would leak the solution.
json questionJson(const Question& q) {
  return {{"id", q.id},           {"topic", q.topic},   {"skill", q.skill},
          {"kind", q.kind},       {"title", q.title},   {"difficulty", q.difficulty},
          {"prompt", q.prompt},   {"options", q.options}, {"starterCode", q.starterCode}};
}

json attemptJson(const Attempt& a, const Question& q) {
  json out = {{"id", a.id},
              {"questionId", a.questionId},
              {"questionTitle", q.title},
              {"topic", q.topic},
              {"status", a.status},
              {"answer", a.answer},
              {"createdAt", a.createdAt},
              {"feedback", a.feedback},
              {"score", a.score ? json(*a.score) : json(nullptr)}};
  if (q.kind == "mcq" && a.status == "done") out["correctOption"] = *q.correctOption;
  return out;
}

json roomJson(const Room& r) {
  return {{"code", r.code}, {"title", r.title}, {"language", r.language}, {"createdAt", r.createdAt},
          {"questionId", r.questionId ? json(*r.questionId) : json(nullptr)}};
}

std::int64_t now() { return static_cast<std::int64_t>(std::time(nullptr)); }

// ---- authentication ------------------------------------------------------
void authRoutes(App& app, Services s) {
  CROW_ROUTE(app, "/api/auth/register").methods(crow::HTTPMethod::Post)([s](const crow::request& req) {
    return guard([&] {
      const json body = parseBody(req);
      const std::string email = lower(trim(stringField(body, "email")));
      const std::string name = trim(stringField(body, "name"));
      const std::string password = stringField(body, "password");
      if (auto errors = validateRegistration(email, name, password); !errors.empty())
        throw ApiError(422, "validation_failed", "Check the highlighted fields.", errors);
      const auto user = Users(s.db).create(email, name, hashPassword(password));
      if (!user)
        throw ApiError(409, "email_taken", "An account with this email already exists.",
                       {{"email", "Already registered. Sign in instead."}});
      return reply(201, {{"token", s.tokens.issue(user->id)}, {"user", userJson(*user)}});
    });
  });

  CROW_ROUTE(app, "/api/auth/login").methods(crow::HTTPMethod::Post)([s](const crow::request& req) {
    return guard([&] {
      const json body = parseBody(req);
      const std::string email = lower(trim(stringField(body, "email")));
      const std::string password = stringField(body, "password");
      const auto user = Users(s.db).byEmail(email);
      // Hash even when the email is unknown, so response time does not reveal which emails exist.
      static const std::string dummy = hashPassword("not-a-real-password-1");
      const bool ok = password.size() <= 128 && verifyPassword(password, user ? user->passwordHash : dummy);
      if (!user || !ok) throw ApiError(401, "bad_credentials", "Email or password is incorrect.");
      return reply(200, {{"token", s.tokens.issue(user->id)}, {"user", userJson(*user)}});
    });
  });

  // Always the same answer, whether or not the email has an account, so this cannot be used to
  // find out who is registered.
  CROW_ROUTE(app, "/api/auth/forgot-password").methods(crow::HTTPMethod::Post)([s](const crow::request& req) {
    return guard([&] {
      const json body = parseBody(req);
      const std::string email = lower(trim(stringField(body, "email")));
      if (!isEmail(email))
        throw ApiError(422, "validation_failed", "Check the highlighted fields.", {{"email", "Enter a valid email address."}});
      s.passwordReset.request(email, now());
      return reply(200, {{"message", "If an account exists for that email, we sent a 6-digit code. It expires in 10 minutes."}});
    });
  });

  CROW_ROUTE(app, "/api/auth/reset-password").methods(crow::HTTPMethod::Post)([s](const crow::request& req) {
    return guard([&] {
      const json body = parseBody(req);
      const std::string email = lower(trim(stringField(body, "email")));
      const std::string code = trim(stringField(body, "code"));
      const std::string password = stringField(body, "password");
      if (const auto problem = passwordProblem(password); !problem.empty())
        throw ApiError(422, "validation_failed", "Check the highlighted fields.", {{"password", problem}});
      const bool ok = isResetCode(code) &&
                      s.passwordReset.confirm(email, code, password, now()) == PasswordResetService::Result::Ok;
      if (!ok) throw ApiError(400, "invalid_code", "That code is wrong or has expired. Ask for a new one.");
      return reply(200, {{"message", "Password updated. You can sign in now."}});
    });
  });

  CROW_ROUTE(app, "/api/auth/me")([s](const crow::request& req) {
    return guard([&] { return reply(200, {{"user", userJson(requireUser(req, s))}}); });
  });
}

// ---- admin: who has signed up -----------------------------------------------
// Switched off unless ADMIN_KEY is set. Answers 404 (not 401) when off or wrong, so the page
// does not announce itself. Lists emails and names, never passwords.
void adminRoutes(App& app, Services s) {
  CROW_ROUTE(app, "/api/admin/users")([s](const crow::request& req) {
    return guard([&] {
      const char* given = req.url_params.get("key");
      const std::string key = given ? given : "";
      const bool ok = s.adminKey.size() >= 16 && key.size() == s.adminKey.size() &&
                      CRYPTO_memcmp(key.data(), s.adminKey.data(), key.size()) == 0;
      if (!ok) throw ApiError(404, "not_found", "Not found.");
      json users = json::array();
      for (const auto& u : Users(s.db).all()) {
        char when[32];
        const std::time_t t = static_cast<std::time_t>(u.createdAt);
        std::tm utc{};
        gmtime_r(&t, &utc);
        std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S UTC", &utc);
        users.push_back({{"id", u.id}, {"name", u.name}, {"email", u.email}, {"signedUp", when}});
      }
      return reply(200, {{"count", users.size()}, {"users", users}});
    });
  });
}

// ---- questions, attempts, dashboard --------------------------------------
void practiceRoutes(App& app, Services s) {
  CROW_ROUTE(app, "/api/questions")([s](const crow::request& req) {
    return guard([&] {
      const User user = requireUser(req, s);
      std::map<std::int64_t, std::int64_t> best;
      for (const auto& a : Attempts(s.db).forUser(user.id, 2000))
        if (a.score) best[a.questionId] = std::max(best[a.questionId], *a.score);
      const char* topic = req.url_params.get("topic");
      const char* kind = req.url_params.get("kind");
      const char* difficulty = req.url_params.get("difficulty");
      json items = json::array();
      for (const auto& q : Questions(s.db).all()) {
        if ((topic && q.topic != topic) || (kind && q.kind != kind) || (difficulty && q.difficulty != difficulty))
          continue;
        json item = questionJson(q);
        item["bestScore"] = best.count(q.id) ? json(best[q.id]) : json(nullptr);
        items.push_back(item);
      }
      return reply(200, {{"questions", items}});
    });
  });

  CROW_ROUTE(app, "/api/questions/<int>")([s](const crow::request& req, int id) {
    return guard([&] {
      requireUser(req, s);
      const auto q = Questions(s.db).byId(id);
      if (!q) throw ApiError(404, "not_found", "That question does not exist.");
      return reply(200, {{"question", questionJson(*q)}});
    });
  });

  CROW_ROUTE(app, "/api/questions/<int>/attempts")
      .methods(crow::HTTPMethod::Post)([s](const crow::request& req, int id) {
        return guard([&] {
          const User user = requireUser(req, s);
          if (!s.attemptLimiter->allow(std::to_string(user.id)))
            throw ApiError(429, "rate_limited", "You are submitting very fast. Wait a few seconds.");
          const json body = parseBody(req);
          const auto q = Questions(s.db).byId(id);
          if (!q) throw ApiError(404, "not_found", "That question does not exist.");
          Attempts attempts(s.db);

          if (q->kind == "mcq") {  // graded instantly, no AI needed
            if (!body.contains("choice") || !body["choice"].is_number_integer())
              throw ApiError(422, "validation_failed", "Choose an option.", {{"choice", "Choose an option."}});
            const auto choice = body["choice"].get<std::int64_t>();
            if (choice < 0 || choice >= static_cast<std::int64_t>(q->options.size()))
              throw ApiError(422, "validation_failed", "Choose an option.", {{"choice", "Out of range."}});
            const bool right = choice == *q->correctOption;
            const auto attemptId = attempts.create(user.id, q->id, q->options[static_cast<size_t>(choice)], now());
            Review r;
            r.score = right ? 100 : 0;
            r.summary = right ? "Correct." : "Not quite. Read the explanation and try a related question.";
            r.betterApproach = q->referenceAnswer;
            r.provider = "answer-key";
            attempts.complete(attemptId, r.score, r.toJson());
            return reply(201, {{"attempt", attemptJson(*attempts.byId(attemptId), *q)}});
          }

          const std::string answer = trim(stringField(body, "answer"));
          if (answer.empty() || answer.size() > 10000)
            throw ApiError(422, "validation_failed", "Write an answer first.",
                           {{"answer", "Use 1 to 10,000 characters."}});
          const auto attemptId = attempts.create(user.id, q->id, answer, now());
          s.feedback.submit(attemptId);
          // 202 Accepted: the review runs in the background and the client polls for it.
          return reply(202, {{"attempt", attemptJson(*attempts.byId(attemptId), *q)}});
        });
      });

  CROW_ROUTE(app, "/api/attempts/<int>")([s](const crow::request& req, int id) {
    return guard([&] {
      const User user = requireUser(req, s);
      const auto attempt = Attempts(s.db).byId(id);
      // Same 404 for "missing" and "not yours", so ids cannot be probed.
      if (!attempt || attempt->userId != user.id) throw ApiError(404, "not_found", "Attempt not found.");
      return reply(200, {{"attempt", attemptJson(*attempt, *Questions(s.db).byId(attempt->questionId))}});
    });
  });

  CROW_ROUTE(app, "/api/attempts")([s](const crow::request& req) {
    return guard([&] {
      const User user = requireUser(req, s);
      std::map<std::int64_t, Question> questions;
      for (auto& q : Questions(s.db).all()) questions[q.id] = q;
      json items = json::array();
      for (const auto& a : Attempts(s.db).forUser(user.id, 30))
        items.push_back(attemptJson(a, questions[a.questionId]));
      return reply(200, {{"attempts", items}});
    });
  });

  CROW_ROUTE(app, "/api/dashboard")([s](const crow::request& req) {
    return guard([&] {
      const User user = requireUser(req, s);
      int offset = 0;
      if (const char* value = req.url_params.get("tzOffset")) offset = std::atoi(value);
      if (offset < -720 || offset > 840) throw ApiError(422, "validation_failed", "tzOffset is out of range.");
      return reply(200, buildDashboard(Attempts(s.db).forUser(user.id, 5000), Questions(s.db).all(), now(), offset));
    });
  });
}

// ---- interview rooms -------------------------------------------------------
void roomRoutes(App& app, Services s) {
  CROW_ROUTE(app, "/api/rooms").methods(crow::HTTPMethod::Get, crow::HTTPMethod::Post)(
      [s](const crow::request& req) {
        return guard([&] {
          const User user = requireUser(req, s);
          Rooms rooms(s.db);
          if (req.method == crow::HTTPMethod::Get) {
            json items = json::array();
            for (const auto& r : rooms.forUser(user.id)) items.push_back(roomJson(r));
            return reply(200, {{"rooms", items}});
          }
          const json body = parseBody(req);
          const std::string title = trim(stringField(body, "title"));
          if (title.size() < 2 || title.size() > 80)
            throw ApiError(422, "validation_failed", "Check the highlighted fields.",
                           {{"title", "Use 2 to 80 characters."}});
          std::optional<std::int64_t> questionId;
          if (body.contains("questionId") && !body["questionId"].is_null()) {
            if (!body["questionId"].is_number_integer() ||
                !Questions(s.db).byId(body["questionId"].get<std::int64_t>()))
              throw ApiError(422, "validation_failed", "Unknown question.", {{"questionId", "Unknown question."}});
            questionId = body["questionId"].get<std::int64_t>();
          }
          return reply(201, {{"room", roomJson(rooms.create(title, user.id, questionId))}});
        });
      });

  CROW_ROUTE(app, "/api/rooms/<string>")([s](const crow::request& req, const std::string& code) {
    return guard([&] {
      requireUser(req, s);
      const auto room = Rooms(s.db).byCode(code);
      if (!room) throw ApiError(404, "not_found", "This room does not exist.");
      return reply(200, {{"room", roomJson(*room)}});
    });
  });
}

// ---- WebSocket ---------------------------------------------------------------
struct CrowPeer : Peer {
  explicit CrowPeer(crow::websocket::connection& c, std::string room) : connection(c), code(std::move(room)) {}
  void send(const std::string& text) override { connection.send_text(text); }
  crow::websocket::connection& connection;
  std::string code;
  bool joined = false;
};

void socketRoutes(App& app, Services s) {
  struct Registry {
    std::mutex mutex;
    std::unordered_map<crow::websocket::connection*, std::shared_ptr<CrowPeer>> peers;
  };
  auto registry = std::make_shared<Registry>();

  auto find = [registry](crow::websocket::connection& c) -> std::shared_ptr<CrowPeer> {
    std::lock_guard lock(registry->mutex);
    const auto it = registry->peers.find(&c);
    return it == registry->peers.end() ? nullptr : it->second;
  };

  // The room code travels in the query string. The token does NOT: URLs end up in
  // logs, so the client sends it as the first message after connecting.
  CROW_WEBSOCKET_ROUTE(app, "/ws/room")
      .onaccept([](const crow::request& req, std::optional<crow::response>& res, void** userdata) {
        const char* code = req.url_params.get("code");
        if (!code || std::string(code).size() > 16) {
          res = crow::response(400);
          return;
        }
        *userdata = new std::string(code);
      })
      .onopen([registry](crow::websocket::connection& c) {
        std::unique_ptr<std::string> code(static_cast<std::string*>(c.userdata()));
        c.userdata(nullptr);
        std::lock_guard lock(registry->mutex);
        registry->peers[&c] = std::make_shared<CrowPeer>(c, code ? *code : "");
      })
      .onmessage([s, find](crow::websocket::connection& c, const std::string& data, bool binary) {
        const auto peer = find(c);
        if (!peer || binary) return;
        try {
          if (peer->joined) return s.hub.message(peer.get(), data);
          const json auth = json::parse(data, nullptr, false);
          std::string problem = "Sign in to join this room.";
          if (auth.is_object() && auth.value("type", "") == "auth" && auth.contains("token") &&
              auth["token"].is_string()) {
            if (auto id = s.tokens.verify(auth["token"].get<std::string>()))
              if (auto user = Users(s.db).byId(*id)) problem = s.hub.join(peer->code, *user, peer.get());
          }
          if (problem.empty()) {
            peer->joined = true;
          } else {
            // The reason travels inside the close frame. (A separate message would lose the race:
            // Crow queues sends but performs close() at once on this thread.)
            c.close(problem, crow::websocket::PolicyViolated);
          }
        } catch (const std::exception& e) {
          log::error("websocket message failed", {{"error", e.what()}});
        }
      })
      .onclose([s, registry, find](crow::websocket::connection& c, const std::string&, uint16_t) {
        if (const auto peer = find(c)) s.hub.leave(peer.get());
        std::lock_guard lock(registry->mutex);
        registry->peers.erase(&c);
      });
}

}  // namespace

void registerRoutes(App& app, Services services) {
  CROW_ROUTE(app, "/api/health")([services] {
    return reply(200, {{"status", "ok"}, {"aiProvider", services.feedback.providerName()}});
  });
  authRoutes(app, services);
  adminRoutes(app, services);
  practiceRoutes(app, services);
  roomRoutes(app, services);
  socketRoutes(app, services);
}

}  // namespace pp::http
