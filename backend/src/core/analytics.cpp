#include "core/analytics.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace pp {

std::int64_t dayNumber(std::int64_t epochSeconds, int tzOffsetMinutes) {
  return static_cast<std::int64_t>(std::floor(static_cast<double>(epochSeconds + tzOffsetMinutes * 60) / 86400.0));
}

int currentStreak(const std::set<std::int64_t>& days, std::int64_t today) {
  std::int64_t day = days.count(today) ? today : today - 1;
  int streak = 0;
  while (days.count(day)) {
    ++streak;
    --day;
  }
  return streak;
}

int longestStreak(const std::set<std::int64_t>& days) {
  int best = 0, run = 0;
  std::int64_t previous = 0;
  for (auto day : days) {
    run = (run > 0 && day == previous + 1) ? run + 1 : 1;
    previous = day;
    best = std::max(best, run);
  }
  return best;
}

json buildDashboard(const std::vector<Attempt>& attempts, const std::vector<Question>& questions,
                    std::int64_t nowSeconds, int tzOffsetMinutes) {
  std::map<std::int64_t, const Question*> byId;
  std::vector<std::string> topics = {"DSA", "OOP", "DBMS", "OS"}, skills;
  for (const auto& q : questions) {
    byId[q.id] = &q;
    if (std::find(skills.begin(), skills.end(), q.skill) == skills.end()) skills.push_back(q.skill);
  }

  std::vector<const Attempt*> done;  // oldest first
  for (const auto& a : attempts)
    if (a.status == "done" && a.score && byId.count(a.questionId)) done.push_back(&a);
  std::stable_sort(done.begin(), done.end(), [](auto* a, auto* b) {
    return a->createdAt != b->createdAt ? a->createdAt < b->createdAt : a->id < b->id;
  });

  const std::int64_t today = dayNumber(nowSeconds, tzOffsetMinutes);
  std::set<std::int64_t> days;
  std::map<std::int64_t, int> perDay;
  std::map<std::string, std::pair<int, int>> topicCounts;  // {passed, total}
  std::map<std::int64_t, int> latest;                      // question -> latest score
  int passed = 0;
  for (const auto* a : done) {
    const auto day = dayNumber(a->createdAt, tzOffsetMinutes);
    days.insert(day);
    ++perDay[day];
    auto& counts = topicCounts[byId[a->questionId]->topic];
    ++counts.second;
    if (*a->score >= kPassScore) {
      ++counts.first;
      ++passed;
    }
  }

  // Mastery of a skill = average of the latest score on each question tried in it.
  auto mastery = [&](const std::map<std::int64_t, int>& scores) {
    std::map<std::string, std::pair<int, int>> sums;
    for (const auto& [questionId, score] : scores) {
      auto& s = sums[byId[questionId]->skill];
      s.first += score;
      ++s.second;
    }
    json out = json::array();
    for (const auto& skill : skills) {
      const auto s = sums[skill];
      out.push_back(s.second ? static_cast<int>(std::lround(static_cast<double>(s.first) / s.second)) : 0);
    }
    return out;
  };

  // One radar snapshot at the end of each of the last 14 days (drives the replay slider).
  json history = json::array();
  size_t next = 0;
  for (std::int64_t day = today - 13; day <= today; ++day) {
    while (next < done.size() && dayNumber(done[next]->createdAt, tzOffsetMinutes) <= day) {
      latest[done[next]->questionId] = static_cast<int>(*done[next]->score);
      ++next;
    }
    history.push_back({{"daysAgo", today - day}, {"values", mastery(latest)}});
  }

  json topicStats = json::array();
  for (const auto& topic : topics) {
    const auto [ok, total] = topicCounts[topic];
    topicStats.push_back({{"topic", topic}, {"attempts", total},
                          {"accuracy", total ? static_cast<int>(std::lround(100.0 * ok / total)) : 0}});
  }

  // Weakest practised skills first, each with a concrete next question.
  const json currentValues = mastery(latest);
  std::vector<std::pair<int, size_t>> ranked;
  for (size_t i = 0; i < skills.size(); ++i) {
    const int value = currentValues[i];
    if (value < kPassScore) ranked.push_back({value, i});
  }
  std::sort(ranked.begin(), ranked.end());
  json suggestions = json::array();
  for (const auto& [value, index] : ranked) {
    if (suggestions.size() == 3) break;
    const Question* pick = nullptr;
    for (const auto& q : questions) {
      if (q.skill != skills[index]) continue;
      const auto seen = latest.find(q.id);
      if (seen == latest.end()) {
        pick = &q;
        break;
      }
      if (seen->second < kPassScore && !pick) pick = &q;
    }
    if (!pick) continue;
    suggestions.push_back({{"skill", skills[index]}, {"mastery", value}, {"questionId", pick->id},
                           {"questionTitle", pick->title}});
  }

  json activity = json::array();
  for (std::int64_t day = today - 83; day <= today; ++day)
    activity.push_back({{"daysAgo", today - day}, {"count", perDay.count(day) ? perDay[day] : 0}});

  const int total = static_cast<int>(done.size());
  return {{"totalAttempts", total},
          {"accuracy", total ? static_cast<int>(std::lround(100.0 * passed / total)) : 0},
          {"currentStreak", currentStreak(days, today)},
          {"longestStreak", longestStreak(days)},
          {"solved", std::count_if(latest.begin(), latest.end(), [](auto& p) { return p.second >= kPassScore; })},
          {"totalQuestions", questions.size()},
          {"topics", topicStats},
          {"radar", {{"skills", skills}, {"values", currentValues}, {"history", history}}},
          {"suggestions", suggestions},
          {"activity", activity}};
}

}  // namespace pp
