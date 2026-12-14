// Loads the question bank and creates the demo accounts with realistic history.
#pragma once
#include <string>

#include "db/database.hpp"

namespace pp {

constexpr const char* kDemoEmail = "demo@preppilot.dev";
constexpr const char* kPartnerEmail = "partner@preppilot.dev";
constexpr const char* kDemoPassword = "DemoPass123!";

// Safe to run on every start: questions are updated in place by slug.
int seedQuestions(Database& db, const std::string& jsonFile);
// Does nothing if the demo account already exists.
void seedDemo(Database& db, std::int64_t nowSeconds);

}  // namespace pp
