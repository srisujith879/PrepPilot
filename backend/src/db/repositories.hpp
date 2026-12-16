// Data-access layer: the only place in the project that contains SQL queries.
#pragma once
#include <map>

#include "core/models.hpp"
#include "db/database.hpp"

namespace pp {

class Users {
 public:
  explicit Users(Database& db) : db_(db) {}
  // Returns nullopt when the email is already registered.
  std::optional<User> create(const std::string& email, const std::string& name, const std::string& hash);
  std::optional<User> byEmail(const std::string& email);
  std::optional<User> byId(std::int64_t id);
  std::vector<UserSummary> all();  // newest first
  void setPassword(std::int64_t id, const std::string& hash);

 private:
  Database& db_;
};

// At most one reset code per user; asking for a new one replaces the old one.
class PasswordResets {
 public:
  explicit PasswordResets(Database& db) : db_(db) {}
  void replace(std::int64_t userId, const std::string& codeHash, std::int64_t expiresAt, std::int64_t now);
  std::optional<PasswordReset> forUser(std::int64_t userId);
  void addAttempt(std::int64_t id);
  void removeForUser(std::int64_t userId);

 private:
  Database& db_;
};

class Questions {
 public:
  explicit Questions(Database& db) : db_(db) {}
  void upsert(const Question& q);
  std::vector<Question> all();
  std::optional<Question> byId(std::int64_t id);

 private:
  Database& db_;
};

class Attempts {
 public:
  explicit Attempts(Database& db) : db_(db) {}
  std::int64_t create(std::int64_t userId, std::int64_t questionId, const std::string& answer, std::int64_t at);
  void complete(std::int64_t id, int score, const json& feedback);
  std::optional<Attempt> byId(std::int64_t id);
  std::vector<Attempt> forUser(std::int64_t userId, int limit);  // newest first
  std::vector<std::int64_t> pendingIds();

 private:
  Database& db_;
};

class Rooms {
 public:
  static constexpr int kMaxMembers = 2;
  explicit Rooms(Database& db) : db_(db) {}
  Room create(const std::string& title, std::int64_t ownerId, std::optional<std::int64_t> questionId);
  std::optional<Room> byCode(const std::string& code);
  std::vector<Room> forUser(std::int64_t userId);
  // Adds the user if there is a free seat. False means the room is full.
  bool join(std::int64_t roomId, std::int64_t userId);
  ChatMessage addMessage(std::int64_t roomId, std::int64_t userId, const std::string& body);
  std::vector<ChatMessage> messages(std::int64_t roomId, int limit);  // oldest first
  void addUpdate(std::int64_t roomId, const std::string& data);
  std::vector<std::string> updates(std::int64_t roomId);
  void setLanguage(std::int64_t roomId, const std::string& language);

 private:
  Database& db_;
};

}  // namespace pp
