// Plain data types shared by the layers.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pp {

using json = nlohmann::json;

struct User {
  std::int64_t id = 0;
  std::string email, name, passwordHash;
};

// What the admin list shows. Never includes the password hash.
struct UserSummary {
  std::int64_t id = 0, createdAt = 0;
  std::string email, name;
};

struct PasswordReset {
  std::int64_t id = 0, userId = 0, expiresAt = 0, createdAt = 0;
  int attempts = 0;
  std::string codeHash;
};

struct Concept {
  std::string name;
  std::vector<std::string> keywords;  // any one of these counts as covering the concept
};

struct Question {
  std::int64_t id = 0;
  std::string slug, topic, skill, kind, difficulty, title, prompt;
  std::vector<std::string> options;
  std::optional<std::int64_t> correctOption;
  std::vector<Concept> rubric;
  std::string referenceAnswer, starterCode;
};

struct Attempt {
  std::int64_t id = 0, userId = 0, questionId = 0, createdAt = 0;
  std::string answer, status;
  std::optional<std::int64_t> score;
  json feedback;  // null while pending
};

struct Room {
  std::int64_t id = 0, ownerId = 0, createdAt = 0;
  std::string code, title, language;
  std::optional<std::int64_t> questionId;
};

struct ChatMessage {
  std::int64_t id = 0, userId = 0, createdAt = 0;
  std::string userName, body;
};

}  // namespace pp
