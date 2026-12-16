#include "db/repositories.hpp"

#include <openssl/rand.h>

#include <algorithm>
#include <ctime>

namespace pp {
namespace {

std::int64_t now() { return static_cast<std::int64_t>(std::time(nullptr)); }

User readUser(const Statement& s) { return {s.integer(0), s.text(1), s.text(2), s.text(3)}; }
constexpr const char* kUserColumns = "SELECT id, email, name, password_hash FROM users ";

constexpr const char* kQuestionColumns =
    "SELECT id, slug, topic, skill, kind, difficulty, title, prompt, options_json, correct_option, "
    "rubric_json, reference_answer, starter_code FROM questions ";

Question readQuestion(const Statement& s) {
  Question q;
  q.id = s.integer(0);
  q.slug = s.text(1);
  q.topic = s.text(2);
  q.skill = s.text(3);
  q.kind = s.text(4);
  q.difficulty = s.text(5);
  q.title = s.text(6);
  q.prompt = s.text(7);
  q.options = json::parse(s.text(8)).get<std::vector<std::string>>();
  q.correctOption = s.optionalInteger(9);
  for (const auto& item : json::parse(s.text(10)))
    q.rubric.push_back({item.at("concept"), item.at("keywords").get<std::vector<std::string>>()});
  q.referenceAnswer = s.text(11);
  q.starterCode = s.text(12);
  return q;
}

constexpr const char* kAttemptColumns =
    "SELECT id, user_id, question_id, answer, status, score, feedback_json, created_at FROM attempts ";

Attempt readAttempt(const Statement& s) {
  Attempt a;
  a.id = s.integer(0);
  a.userId = s.integer(1);
  a.questionId = s.integer(2);
  a.answer = s.text(3);
  a.status = s.text(4);
  a.score = s.optionalInteger(5);
  const std::string feedback = s.text(6);
  if (!feedback.empty()) a.feedback = json::parse(feedback);
  a.createdAt = s.integer(7);
  return a;
}

constexpr const char* kRoomColumns =
    "SELECT r.id, r.owner_id, r.created_at, r.code, r.title, r.language, r.question_id FROM rooms r ";

Room readRoom(const Statement& s) {
  return {s.integer(0), s.integer(1), s.integer(2), s.text(3), s.text(4), s.text(5), s.optionalInteger(6)};
}

// Unguessable room code from a cryptographic random source. No look-alike characters.
std::string randomCode() {
  static const std::string alphabet = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
  unsigned char bytes[8];
  if (RAND_bytes(bytes, sizeof bytes) != 1) throw DbError("random generator failed");
  std::string code;
  for (unsigned char b : bytes) code += alphabet[b % alphabet.size()];
  return code;
}

}  // namespace

std::optional<User> Users::create(const std::string& email, const std::string& name, const std::string& hash) {
  Transaction tx(db_);
  if (byEmail(email)) return std::nullopt;
  db_.run("INSERT INTO users (email, name, password_hash, created_at) VALUES (?, ?, ?, ?)", email, name,
          hash, now());
  User user{db_.lastInsertId(), email, name, hash};
  tx.commit();
  return user;
}

std::optional<User> Users::byEmail(const std::string& email) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kUserColumns) + "WHERE email = ?");
  s.bind(1, email);
  if (!s.step()) return std::nullopt;
  return readUser(s);
}

std::optional<User> Users::byId(std::int64_t id) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kUserColumns) + "WHERE id = ?");
  s.bind(1, id);
  if (!s.step()) return std::nullopt;
  return readUser(s);
}

std::vector<UserSummary> Users::all() {
  auto guard = db_.lock();
  Statement s(db_.handle(), "SELECT id, email, name, created_at FROM users ORDER BY created_at DESC, id DESC");
  std::vector<UserSummary> out;
  while (s.step()) out.push_back({s.integer(0), s.integer(3), s.text(1), s.text(2)});
  return out;
}

void Users::setPassword(std::int64_t id, const std::string& hash) {
  db_.run("UPDATE users SET password_hash = ? WHERE id = ?", hash, id);
}

void PasswordResets::replace(std::int64_t userId, const std::string& codeHash, std::int64_t expiresAt,
                             std::int64_t now) {
  db_.run("INSERT INTO password_resets (user_id, code_hash, attempts, expires_at, created_at) "
          "VALUES (?, ?, 0, ?, ?) ON CONFLICT(user_id) DO UPDATE SET code_hash = excluded.code_hash, "
          "attempts = 0, expires_at = excluded.expires_at, created_at = excluded.created_at",
          userId, codeHash, expiresAt, now);
}

std::optional<PasswordReset> PasswordResets::forUser(std::int64_t userId) {
  auto guard = db_.lock();
  Statement s(db_.handle(),
              "SELECT id, user_id, code_hash, attempts, expires_at, created_at FROM password_resets WHERE user_id = ?");
  s.bind(1, userId);
  if (!s.step()) return std::nullopt;
  PasswordReset r;
  r.id = s.integer(0);
  r.userId = s.integer(1);
  r.codeHash = s.text(2);
  r.attempts = static_cast<int>(s.integer(3));
  r.expiresAt = s.integer(4);
  r.createdAt = s.integer(5);
  return r;
}

void PasswordResets::addAttempt(std::int64_t id) {
  db_.run("UPDATE password_resets SET attempts = attempts + 1 WHERE id = ?", id);
}

void PasswordResets::removeForUser(std::int64_t userId) {
  db_.run("DELETE FROM password_resets WHERE user_id = ?", userId);
}

void Questions::upsert(const Question& q) {
  json rubric = json::array();
  for (const auto& c : q.rubric) rubric.push_back({{"concept", c.name}, {"keywords", c.keywords}});
  db_.run(
      "INSERT INTO questions (slug, topic, skill, kind, difficulty, title, prompt, options_json, "
      "correct_option, rubric_json, reference_answer, starter_code) VALUES (?,?,?,?,?,?,?,?,?,?,?,?) "
      "ON CONFLICT(slug) DO UPDATE SET topic=excluded.topic, skill=excluded.skill, kind=excluded.kind, "
      "difficulty=excluded.difficulty, title=excluded.title, prompt=excluded.prompt, "
      "options_json=excluded.options_json, correct_option=excluded.correct_option, "
      "rubric_json=excluded.rubric_json, reference_answer=excluded.reference_answer, "
      "starter_code=excluded.starter_code",
      q.slug, q.topic, q.skill, q.kind, q.difficulty, q.title, q.prompt, json(q.options).dump(),
      q.correctOption, rubric.dump(), q.referenceAnswer, q.starterCode);
}

std::vector<Question> Questions::all() {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kQuestionColumns) + "ORDER BY id");
  std::vector<Question> out;
  while (s.step()) out.push_back(readQuestion(s));
  return out;
}

std::optional<Question> Questions::byId(std::int64_t id) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kQuestionColumns) + "WHERE id = ?");
  s.bind(1, id);
  if (!s.step()) return std::nullopt;
  return readQuestion(s);
}

std::int64_t Attempts::create(std::int64_t userId, std::int64_t questionId, const std::string& answer,
                              std::int64_t at) {
  auto guard = db_.lock();
  db_.run("INSERT INTO attempts (user_id, question_id, answer, status, created_at) VALUES (?,?,?,'pending',?)",
          userId, questionId, answer, at);
  return db_.lastInsertId();
}

void Attempts::complete(std::int64_t id, int score, const json& feedback) {
  db_.run("UPDATE attempts SET status = 'done', score = ?, feedback_json = ? WHERE id = ?", score,
          feedback.dump(-1, ' ', false, json::error_handler_t::replace), id);
}

std::optional<Attempt> Attempts::byId(std::int64_t id) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kAttemptColumns) + "WHERE id = ?");
  s.bind(1, id);
  if (!s.step()) return std::nullopt;
  return readAttempt(s);
}

std::vector<Attempt> Attempts::forUser(std::int64_t userId, int limit) {
  auto guard = db_.lock();
  Statement s(db_.handle(),
              std::string(kAttemptColumns) + "WHERE user_id = ? ORDER BY created_at DESC, id DESC LIMIT ?");
  s.bind(1, userId);
  s.bind(2, limit);
  std::vector<Attempt> out;
  while (s.step()) out.push_back(readAttempt(s));
  return out;
}

std::vector<std::int64_t> Attempts::pendingIds() {
  auto guard = db_.lock();
  Statement s(db_.handle(), "SELECT id FROM attempts WHERE status = 'pending' ORDER BY id");
  std::vector<std::int64_t> out;
  while (s.step()) out.push_back(s.integer(0));
  return out;
}

Room Rooms::create(const std::string& title, std::int64_t ownerId, std::optional<std::int64_t> questionId) {
  Transaction tx(db_);
  std::string code = randomCode();
  while (byCode(code)) code = randomCode();
  const auto at = now();
  db_.run("INSERT INTO rooms (code, title, owner_id, question_id, created_at) VALUES (?,?,?,?,?)", code, title,
          ownerId, questionId, at);
  const auto id = db_.lastInsertId();
  db_.run("INSERT INTO room_members (room_id, user_id) VALUES (?, ?)", id, ownerId);
  tx.commit();
  return {id, ownerId, at, code, title, "cpp", questionId};
}

std::optional<Room> Rooms::byCode(const std::string& code) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kRoomColumns) + "WHERE r.code = ?");
  s.bind(1, code);
  if (!s.step()) return std::nullopt;
  return readRoom(s);
}

std::vector<Room> Rooms::forUser(std::int64_t userId) {
  auto guard = db_.lock();
  Statement s(db_.handle(), std::string(kRoomColumns) +
                                "JOIN room_members m ON m.room_id = r.id WHERE m.user_id = ? "
                                "ORDER BY r.created_at DESC, r.id DESC LIMIT 20");
  s.bind(1, userId);
  std::vector<Room> out;
  while (s.step()) out.push_back(readRoom(s));
  return out;
}

bool Rooms::join(std::int64_t roomId, std::int64_t userId) {
  Transaction tx(db_);  // count and insert must be atomic, or three users could race in
  {
    Statement member(db_.handle(), "SELECT 1 FROM room_members WHERE room_id = ? AND user_id = ?");
    member.bind(1, roomId);
    member.bind(2, userId);
    if (member.step()) return true;
  }
  {
    Statement count(db_.handle(), "SELECT COUNT(*) FROM room_members WHERE room_id = ?");
    count.bind(1, roomId);
    count.step();
    if (count.integer(0) >= kMaxMembers) return false;
  }
  db_.run("INSERT INTO room_members (room_id, user_id) VALUES (?, ?)", roomId, userId);
  tx.commit();
  return true;
}

ChatMessage Rooms::addMessage(std::int64_t roomId, std::int64_t userId, const std::string& body) {
  auto guard = db_.lock();
  const auto at = now();
  db_.run("INSERT INTO room_messages (room_id, user_id, body, created_at) VALUES (?,?,?,?)", roomId, userId,
          body, at);
  const auto id = db_.lastInsertId();
  Statement s(db_.handle(), "SELECT name FROM users WHERE id = ?");
  s.bind(1, userId);
  s.step();
  return {id, userId, at, s.text(0), body};
}

std::vector<ChatMessage> Rooms::messages(std::int64_t roomId, int limit) {
  auto guard = db_.lock();
  Statement s(db_.handle(),
              "SELECT m.id, m.user_id, m.created_at, u.name, m.body FROM room_messages m "
              "JOIN users u ON u.id = m.user_id WHERE m.room_id = ? ORDER BY m.id DESC LIMIT ?");
  s.bind(1, roomId);
  s.bind(2, limit);
  std::vector<ChatMessage> out;
  while (s.step()) out.push_back({s.integer(0), s.integer(1), s.integer(2), s.text(3), s.text(4)});
  std::reverse(out.begin(), out.end());
  return out;
}

void Rooms::addUpdate(std::int64_t roomId, const std::string& data) {
  db_.run("INSERT INTO room_updates (room_id, data) VALUES (?, ?)", roomId, data);
}

std::vector<std::string> Rooms::updates(std::int64_t roomId) {
  auto guard = db_.lock();
  Statement s(db_.handle(), "SELECT data FROM room_updates WHERE room_id = ? ORDER BY id");
  s.bind(1, roomId);
  std::vector<std::string> out;
  while (s.step()) out.push_back(s.text(0));
  return out;
}

void Rooms::setLanguage(std::int64_t roomId, const std::string& language) {
  db_.run("UPDATE rooms SET language = ? WHERE id = ?", language, roomId);
}

}  // namespace pp
