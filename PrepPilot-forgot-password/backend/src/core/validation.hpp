// Input rules, kept in one place so they can be unit tested.
#pragma once
#include <map>
#include <string>

namespace pp {

using FieldErrors = std::map<std::string, std::string>;

std::string trim(const std::string& value);
std::string lower(std::string value);
bool isEmail(const std::string& value);
// Empty string when the password is acceptable, otherwise the message to show.
std::string passwordProblem(const std::string& password);
bool isResetCode(const std::string& value);  // exactly 6 digits
FieldErrors validateRegistration(const std::string& email, const std::string& name, const std::string& password);
bool isBase64(const std::string& value);

}  // namespace pp
