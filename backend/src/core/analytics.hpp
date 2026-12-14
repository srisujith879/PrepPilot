// Pure functions that turn a user's attempts into dashboard numbers.
#pragma once
#include <set>

#include "core/models.hpp"

namespace pp {

constexpr int kPassScore = 70;

// Calendar day number in the user's time zone (offset in minutes east of UTC).
std::int64_t dayNumber(std::int64_t epochSeconds, int tzOffsetMinutes);
// Consecutive practice days ending today, or yesterday (today is not over yet).
int currentStreak(const std::set<std::int64_t>& days, std::int64_t today);
int longestStreak(const std::set<std::int64_t>& days);
json buildDashboard(const std::vector<Attempt>& attempts, const std::vector<Question>& questions,
                    std::int64_t nowSeconds, int tzOffsetMinutes);

}  // namespace pp
