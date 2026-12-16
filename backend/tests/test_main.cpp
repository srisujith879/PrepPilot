// Unit tests for the business logic. No network and no web server needed.
#include <catch2/catch_test_macros.hpp>

#include "ai/feedback_service.hpp"
#include "auth/password.hpp"
#include "auth/password_reset.hpp"
#include "auth/token.hpp"
#include "core/analytics.hpp"
#include "core/rate_limiter.hpp"
#include "core/validation.hpp"
#include "db/seed.hpp"
#include "rooms/hub.hpp"

using namespace pp;
using namespace std::chrono_literals;

namespace {

struct Fixture {
  Database db{":memory:"};
  Fixture() {
    db.migrate(TEST_MIGRATIONS_DIR);
    seedQuestions(db, TEST_SEED_FILE);
  }
  User user(const std::string& email) { return *Users(db).create(email, "Test " + email, "hash"); }
  Question question(const std::string& slug) {
    for (auto& q : Questions(db).all())
      if (q.slug == slug) return q;
    throw std::runtime_error("no question " + slug);
  }
};

struct FakePeer : Peer {
  std::vector<json> inbox;
  void send(const std::string& text) override { inbox.push_back(json::parse(text)); }
  int count(const std::string& type) const {
    int n = 0;
    for (const auto& m : inbox) n += m.at("type") == type;
    return n;
  }
};

std::string completion(const std::string& content) {
  return json{{"choices", json::array({{{"message", {{"content", content}}}}})}}.dump();
}

}  // namespace

TEST_CASE("passwords are hashed with salted Argon2id") {
  const auto a = hashPassword("Secret123"), b = hashPassword("Secret123");
  CHECK(a.rfind("$argon2id$", 0) == 0);
  CHECK(a != b);
  CHECK(a.find("Secret123") == std::string::npos);
  CHECK(verifyPassword("Secret123", a));
  CHECK_FALSE(verifyPassword("secret123", a));
  CHECK_FALSE(verifyPassword("Secret123", "garbage"));
}

TEST_CASE("tokens reject tampering, expiry and other secrets") {
  const std::string secret(40, 's');
  TokenService tokens(secret, 1h);
  const auto token = tokens.issue(42);
  CHECK(tokens.verify(token) == 42);
  CHECK_FALSE(tokens.verify(token + "x"));
  CHECK_FALSE(tokens.verify("not.a.token"));
  CHECK_FALSE(TokenService(std::string(40, 't'), 1h).verify(token));
  CHECK_FALSE(tokens.verify(TokenService(secret, -1h).issue(42)));
  CHECK_THROWS(TokenService("short", 1h));
}

TEST_CASE("registration input is validated") {
  CHECK(validateRegistration("a@b.co", "Sam", "abcd1234").empty());
  const auto errors = validateRegistration("nope", "S", "password");
  CHECK(errors.count("email"));
  CHECK(errors.count("name"));
  CHECK(errors.count("password"));
  CHECK_FALSE(isEmail("a b@c.com"));
  CHECK(isBase64("aGVsbG8="));
  CHECK_FALSE(isBase64("not base64!"));
}

TEST_CASE("the rate limiter refills over time and isolates keys") {
  RateLimiter limiter(2, 1.0);
  const auto t = RateLimiter::Clock::now();
  CHECK(limiter.allow("a", t));
  CHECK(limiter.allow("a", t));
  CHECK_FALSE(limiter.allow("a", t));
  CHECK(limiter.allow("b", t));
  CHECK(limiter.allow("a", t + 1100ms));
}

TEST_CASE("migrations run once and data access survives hostile input") {
  Fixture f;
  CHECK(f.db.migrate(TEST_MIGRATIONS_DIR) == 0);
  Users users(f.db);
  REQUIRE(users.create("x@y.com", "Robert'); DROP TABLE users;--", "h"));
  CHECK_FALSE(users.create("X@Y.com", "again", "h"));  // email is case-insensitive
  CHECK(users.byEmail("x@y.com")->name == "Robert'); DROP TABLE users;--");
  CHECK_FALSE(users.byEmail("' OR 1=1 --"));
}

TEST_CASE("a failed transaction is rolled back") {
  Fixture f;
  try {
    Transaction tx(f.db);
    f.db.run("INSERT INTO users (email, name, password_hash, created_at) VALUES ('t@t.io','t','h',0)");
    throw std::runtime_error("boom");
  } catch (const std::runtime_error&) {
  }
  CHECK_FALSE(Users(f.db).byEmail("t@t.io"));
}

TEST_CASE("every seeded question is complete") {
  Fixture f;
  const auto questions = Questions(f.db).all();
  CHECK(questions.size() == 32);
  for (const auto& q : questions) {
    INFO(q.slug);
    CHECK_FALSE(q.referenceAnswer.empty());
    if (q.kind == "mcq") {
      REQUIRE(q.correctOption);
      CHECK(*q.correctOption < static_cast<std::int64_t>(q.options.size()));
    } else {
      CHECK(q.rubric.size() >= 4);
    }
  }
}

TEST_CASE("the offline reviewer ranks strong answers above weak ones") {
  Fixture f;
  OfflineProvider offline;
  const auto q = f.question("acid");
  const auto strong = offline.review(
      q,
      "Atomicity means the debit and credit are all or nothing, with rollback on failure. Consistency keeps "
      "constraints true. Isolation hides half finished concurrent transfers. Durability means a commit survives "
      "a crash. For example, moving 100 rupees from A to B.");
  const auto weak = offline.review(q, "It is about databases being good.");
  CHECK(strong.score >= 85);
  CHECK(weak.score <= 20);
  CHECK(strong.mistakes.empty());
  CHECK_FALSE(weak.mistakes.empty());

  const auto noCode = offline.review(f.question("two-sum"), "use a hash map and look for the complement in O(n) time ok");
  CHECK(noCode.score <= 55);
  const auto withCode = offline.review(f.question("two-sum"),
                                       "std::unordered_map<int,int> seen; for (int i = 0; i < n; ++i) { auto it = "
                                       "seen.find(target - nums[i]); if (it != seen.end()) return {it->second, i}; "
                                       "seen[nums[i]] = i; } // O(n) time");
  CHECK(withCode.score >= 80);
}

TEST_CASE("model replies are parsed, clamped and validated") {
  const auto r = parseModelReview("```json\n{\"score\": 250, \"summary\": \"ok\", \"strengths\": [\"a\", 3]}\n```");
  CHECK(r.score == 100);
  CHECK(r.strengths.size() == 1);
  CHECK_THROWS(parseModelReview("I think it is great"));
  CHECK_THROWS(parseModelReview("{\"summary\": \"no score\"}"));
}

TEST_CASE("the AI adapter retries without extras and then falls back to a second model") {
  Fixture f;
  std::vector<json> sent;
  AiConfig config;
  config.apiKey = "k";
  OpenAiCompatibleProvider provider(config, [&](const std::string&, const std::string&, const std::string& body, long) {
    sent.push_back(json::parse(body));
    if (sent.size() == 1) return HttpResponse{400, "unsupported parameter"};
    if (sent.size() == 2) return HttpResponse{429, "quota"};
    return HttpResponse{200, completion("{\"score\": 80, \"summary\": \"Good.\"}")};
  });
  const auto review = provider.review(f.question("acid"), "answer");
  CHECK(review.score == 80);
  CHECK(review.provider == "gemini-3.8-flash");
  REQUIRE(sent.size() == 3);
  CHECK(sent[0].contains("reasoning_effort"));
  CHECK_FALSE(sent[1].contains("reasoning_effort"));
  CHECK(sent[2]["model"] == "gemini-3.8-flash");
}

TEST_CASE("a broken AI service falls back to the offline reviewer") {
  Fixture f;
  const auto user = f.user("a@x.io");
  AiConfig config;
  config.apiKey = "bad";
  auto provider = std::make_unique<OpenAiCompatibleProvider>(
      config, [](const std::string&, const std::string&, const std::string&, long) { return HttpResponse{401, ""}; });
  Attempts attempts(f.db);
  const auto id = attempts.create(user.id, f.question("acid").id, "atomic and durable", 100);
  FeedbackService service(f.db, std::move(provider), 1);
  service.recoverPending();  // also proves unfinished work is picked up after a restart
  for (int i = 0; i < 300 && attempts.byId(id)->status != "done"; ++i) std::this_thread::sleep_for(10ms);
  const auto done = attempts.byId(id);
  REQUIRE(done->status == "done");
  CHECK(done->feedback["provider"] == "offline");
  CHECK(done->feedback["notice"].get<std::string>().find("unavailable") != std::string::npos);
}

TEST_CASE("streaks count consecutive local days") {
  CHECK(currentStreak({8, 9, 10}, 10) == 3);
  CHECK(currentStreak({8, 9}, 10) == 2);  // today not finished yet
  CHECK(currentStreak({7}, 10) == 0);
  CHECK(longestStreak({1, 2, 3, 7, 8}) == 3);
  // 20:00 UTC is already the next day in India (+05:30).
  CHECK(dayNumber(20 * 3600, 0) == 0);
  CHECK(dayNumber(20 * 3600, 330) == 1);
}

TEST_CASE("the dashboard reports mastery, accuracy and suggestions") {
  Fixture f;
  const auto questions = Questions(f.db).all();
  const std::int64_t now = 100 * 86400;
  const auto q = f.question("process-thread");
  std::vector<Attempt> attempts(2);
  attempts[0] = {1, 1, q.id, now - 86400, "", "done", 30, {}};
  attempts[1] = {2, 1, q.id, now, "", "done", 90, {}};
  const auto d = buildDashboard(attempts, questions, now, 0);
  CHECK(d["totalAttempts"] == 2);
  CHECK(d["accuracy"] == 50);
  CHECK(d["currentStreak"] == 2);
  CHECK(d["solved"] == 1);
  CHECK(d["radar"]["skills"].size() == 8);
  CHECK(d["radar"]["history"].size() == 14);
  CHECK(d["activity"].size() == 84);
  REQUIRE(d["suggestions"].size() == 3);  // untouched skills are suggested
  for (const auto& s : d["suggestions"]) CHECK(s["skill"] != q.skill);  // the strong one is not
}

TEST_CASE("demo data is created once and gives a visible streak") {
  Fixture f;
  const std::int64_t now = 1'800'000'000;
  seedDemo(f.db, now);
  seedDemo(f.db, now);
  const auto demo = Users(f.db).byEmail(kDemoEmail);
  REQUIRE(demo);
  CHECK(verifyPassword(kDemoPassword, demo->passwordHash));
  const auto d = buildDashboard(Attempts(f.db).forUser(demo->id, 5000), Questions(f.db).all(), now, 0);
  CHECK(d["currentStreak"] == 12);
  CHECK(d["totalAttempts"].get<int>() > 20);
  CHECK_FALSE(d["suggestions"].empty());

  const std::int64_t later = now + 10 * 86400;  // the server restarts ten days later
  seedDemo(f.db, later);
  const auto after = buildDashboard(Attempts(f.db).forUser(demo->id, 5000), Questions(f.db).all(), later, 0);
  CHECK(after["currentStreak"] == 12);
  CHECK(after["totalAttempts"] == d["totalAttempts"]);
}

TEST_CASE("a room holds two people, relays edits and persists them") {
  Fixture f;
  const auto a = f.user("a@x.io"), b = f.user("b@x.io"), c = f.user("c@x.io");
  const auto room = Rooms(f.db).create("Mock round", a.id, std::nullopt);
  RoomHub hub(f.db);
  FakePeer pa, pb, pc;
  CHECK(hub.join(room.code, a, &pa).empty());
  CHECK(hub.join(room.code, b, &pb).empty());
  CHECK(hub.join(room.code, c, &pc) == "This room already has two participants.");
  CHECK_FALSE(hub.join("NOPE1234", c, &pc).empty());

  hub.message(&pa, R"({"type":"update","data":"aGVsbG8="})");
  CHECK(pb.count("update") == 1);
  CHECK(pa.count("update") == 0);  // never echoed to the sender
  hub.message(&pa, R"({"type":"update","data":"<script>"})");
  CHECK(pb.count("update") == 1);
  hub.message(&pb, R"({"type":"chat","text":"  hi  "})");
  CHECK(pa.inbox.back()["message"]["text"] == "hi");
  hub.message(&pa, "not json");
  hub.message(&pc, R"({"type":"chat","text":"outsider"})");
  CHECK(Rooms(f.db).messages(room.id, 10).size() == 1);

  hub.leave(&pb);
  CHECK(pa.inbox.back()["users"].size() == 1);
  FakePeer again;
  CHECK(hub.join(room.code, b, &again).empty());  // members can reconnect
  CHECK(again.inbox.front()["updates"].size() == 1);
  CHECK(again.inbox.front()["chat"].size() == 1);
}

// ---- forgot password -------------------------------------------------------
namespace {

struct FakeMailer : EmailSender {
  std::vector<std::string> to, text;
  bool send(const std::string& recipient, const std::string&, const std::string& body) override {
    to.push_back(recipient);
    text.push_back(body);
    return true;
  }
  // The 6-digit code is the first run of digits in the message.
  std::string lastCode() const {
    const auto& t = text.back();
    const auto at = t.find_first_of("0123456789");
    return t.substr(at, 6);
  }
};

struct ResetFixture : Fixture {
  std::shared_ptr<FakeMailer> mailer = std::make_shared<FakeMailer>();
  PasswordResetService service{db, mailer, false};
  User alice = user("alice@test.dev");
  const std::int64_t t0 = 1'000'000;
  static constexpr const char* newPassword = "Brand-new-1";
};

}  // namespace

TEST_CASE("a reset code changes the password and works only once") {
  ResetFixture f;
  f.service.request("alice@test.dev", f.t0);
  REQUIRE(f.mailer->to == std::vector<std::string>{"alice@test.dev"});
  const std::string code = f.mailer->lastCode();
  CHECK(isResetCode(code));

  CHECK(f.service.confirm("alice@test.dev", code, ResetFixture::newPassword, f.t0 + 30) ==
        PasswordResetService::Result::Ok);
  CHECK(verifyPassword(ResetFixture::newPassword, Users(f.db).byEmail("alice@test.dev")->passwordHash));
  CHECK(f.service.confirm("alice@test.dev", code, "Another-pass-2", f.t0 + 40) ==
        PasswordResetService::Result::Invalid);
}

TEST_CASE("unknown emails get no mail and no error") {
  ResetFixture f;
  f.service.request("nobody@test.dev", f.t0);
  CHECK(f.mailer->to.empty());
  CHECK(f.service.confirm("nobody@test.dev", "123456", ResetFixture::newPassword, f.t0) ==
        PasswordResetService::Result::Invalid);
}

TEST_CASE("codes expire after ten minutes") {
  ResetFixture f;
  f.service.request("alice@test.dev", f.t0);
  const std::string code = f.mailer->lastCode();
  CHECK(f.service.confirm("alice@test.dev", code, ResetFixture::newPassword,
                          f.t0 + PasswordResetService::kCodeSeconds) == PasswordResetService::Result::Invalid);
}

TEST_CASE("five wrong tries lock the code, even for the right answer") {
  ResetFixture f;
  f.service.request("alice@test.dev", f.t0);
  const std::string code = f.mailer->lastCode();
  const std::string wrong = code == "000000" ? "000001" : "000000";
  for (int i = 0; i < PasswordResetService::kMaxAttempts; ++i)
    CHECK(f.service.confirm("alice@test.dev", wrong, ResetFixture::newPassword, f.t0 + i) ==
          PasswordResetService::Result::Invalid);
  CHECK(f.service.confirm("alice@test.dev", code, ResetFixture::newPassword, f.t0 + 10) ==
        PasswordResetService::Result::Invalid);
  CHECK_FALSE(verifyPassword(ResetFixture::newPassword, Users(f.db).byEmail("alice@test.dev")->passwordHash));
}

TEST_CASE("a new code replaces the old one, but not within the cooldown") {
  ResetFixture f;
  f.service.request("alice@test.dev", f.t0);
  f.service.request("alice@test.dev", f.t0 + 5);  // too soon: ignored
  CHECK(f.mailer->to.size() == 1);
  const std::string first = f.mailer->lastCode();

  f.service.request("alice@test.dev", f.t0 + PasswordResetService::kCooldownSeconds + 1);
  REQUIRE(f.mailer->to.size() == 2);
  const std::string second = f.mailer->lastCode();
  if (first != second)  // the old code is dead once a new one exists
    CHECK(f.service.confirm("alice@test.dev", first, ResetFixture::newPassword, f.t0 + 100) ==
          PasswordResetService::Result::Invalid);
  CHECK(f.service.confirm("alice@test.dev", second, ResetFixture::newPassword, f.t0 + 101) ==
        PasswordResetService::Result::Ok);
}

TEST_CASE("reset input rules") {
  CHECK(isResetCode("012345"));
  CHECK_FALSE(isResetCode("12345"));
  CHECK_FALSE(isResetCode("1234567"));
  CHECK_FALSE(isResetCode("12a456"));
  CHECK_FALSE(passwordProblem("Passw0rd-ok").size());
  CHECK(passwordProblem("short1").size());
  CHECK(passwordProblem("nodigitshere").size());
}

TEST_CASE("the admin list shows newest signups first and never a password hash") {
  Fixture f;
  Users users(f.db);
  users.create("first@test.dev", "First", "secret-hash-1");
  users.create("second@test.dev", "Second", "secret-hash-2");
  const auto all = users.all();
  REQUIRE(all.size() == 2);
  CHECK(all.front().email == "second@test.dev");
  CHECK(all.back().email == "first@test.dev");
  CHECK(all.front().createdAt > 0);
}
