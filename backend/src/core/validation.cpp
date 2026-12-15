#include "core/validation.hpp"

#include <algorithm>
#include <cctype>

namespace pp {

std::string trim(const std::string& value) {
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) return {};
  return value.substr(begin, value.find_last_not_of(" \t\r\n") - begin + 1);
}

std::string lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

bool isEmail(const std::string& value) {
  if (value.size() < 5 || value.size() > 254) return false;
  if (std::any_of(value.begin(), value.end(), [](unsigned char c) { return std::isspace(c) || std::iscntrl(c); }))
    return false;
  const auto at = value.find('@');
  if (at == std::string::npos || at == 0 || value.find('@', at + 1) != std::string::npos) return false;
  const auto dot = value.rfind('.');
  return dot != std::string::npos && dot > at + 1 && dot + 1 < value.size();
}

std::string passwordProblem(const std::string& password) {
  const bool letter = std::any_of(password.begin(), password.end(), [](unsigned char c) { return std::isalpha(c); });
  const bool digit = std::any_of(password.begin(), password.end(), [](unsigned char c) { return std::isdigit(c); });
  if (password.size() < 8 || password.size() > 128 || !letter || !digit)
    return "Use 8 to 128 characters with at least one letter and one number.";
  return {};
}

bool isResetCode(const std::string& value) {
  return value.size() == 6 && std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isdigit(c); });
}

FieldErrors validateRegistration(const std::string& email, const std::string& name, const std::string& password) {
  FieldErrors errors;
  if (!isEmail(email)) errors["email"] = "Enter a valid email address.";
  if (name.size() < 2 || name.size() > 60) errors["name"] = "Name must be 2 to 60 characters.";
  if (const auto problem = passwordProblem(password); !problem.empty()) errors["password"] = problem;
  return errors;
}

bool isBase64(const std::string& value) {
  if (value.empty() || value.size() % 4 != 0) return false;
  size_t end = value.size();
  while (end > 0 && value[end - 1] == '=' && value.size() - end < 2) --end;
  return std::all_of(value.begin(), value.begin() + static_cast<long>(end),
                     [](unsigned char c) { return std::isalnum(c) || c == '+' || c == '/'; });
}

}  // namespace pp
