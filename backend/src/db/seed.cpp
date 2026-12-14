#include "db/seed.hpp"

#include <fstream>

#include "auth/password.hpp"
#include "db/repositories.hpp"

namespace pp {
namespace {
constexpr const char* kSeedAnswer = "(seeded practice answer)";
}

int seedQuestions(Database& db, const std::string& jsonFile) {
  std::ifstream input(jsonFile);
  if (!input) throw DbError("cannot read seed file " + jsonFile);
  const json items = json::parse(input);
  Questions questions(db);
  Transaction tx(db);
  for (const auto& item : items) {
    Question q;
    q.slug = item.at("slug");
    q.topic = item.at("topic");
    q.skill = item.at("skill");
    q.kind = item.at("kind");
    q.difficulty = item.at("difficulty");
    q.title = item.at("title");
    q.prompt = item.at("prompt");
    q.options = item.value("options", std::vector<std::string>{});
    if (item.contains("correctOption")) q.correctOption = item.at("correctOption").get<std::int64_t>();
    for (const auto& c : item.value("rubric", json::array()))
      q.rubric.push_back({c.at("concept"), c.at("keywords").get<std::vector<std::string>>()});
    q.referenceAnswer = item.at("referenceAnswer");
    q.starterCode = item.value("starterCode", "");
    questions.upsert(q);
  }
  tx.commit();
  return static_cast<int>(items.size());
}

void seedDemo(Database& db, std::int64_t nowSeconds) {
  Users users(db);
  if (const auto existing = users.byEmail(kDemoEmail)) {
    // Slide the sample history forward by whole days, so the demo streak is still
    // alive when you open the app a week later. Real attempts are left untouched.
    db.run(
        "UPDATE attempts SET created_at = created_at + 86400 * ((? - (SELECT MAX(created_at) FROM attempts "
        "WHERE user_id = ? AND answer = ?)) / 86400) WHERE user_id = ? AND answer = ?",
        nowSeconds, existing->id, kSeedAnswer, existing->id, kSeedAnswer);
    return;
  }
  const std::string hash = hashPassword(kDemoPassword);
  const User demo = *users.create(kDemoEmail, "Asha Demo", hash);
  users.create(kPartnerEmail, "Ravi Partner", hash);

  const auto questions = Questions(db).all();
  if (questions.empty()) return;
  Attempts attempts(db);
  // Twelve consecutive days of practice whose scores improve over time, so the
  // streak, the radar replay and the weak-topic list all have something to show.
  for (int day = 13; day >= 0; --day) {
    if (day == 12 || day == 13) continue;
    const int perDay = 2 + (day % 3);
    for (int n = 0; n < perDay; ++n) {
      const auto& q = questions[static_cast<size_t>((13 - day) * 3 + n * 5) % questions.size()];
      int score = 42 + (13 - day) * 3 + ((n * 17 + day * 7) % 23);
      if (q.topic == "OS") score -= 25;  // gives the demo an obvious weak area
      if (q.topic == "OOP") score += 8;
      score = std::min(98, std::max(15, score));
      if (q.kind == "mcq") score = score >= 60 ? 100 : 0;
      const std::int64_t at = nowSeconds - day * 86400 - n * 600;
      const auto id = attempts.create(demo.id, q.id, kSeedAnswer, at);
      attempts.complete(id, score,
                        {{"score", score},
                         {"summary", "Sample history created for the demo account."},
                         {"strengths", json::array()},
                         {"mistakes", json::array()},
                         {"betterApproach", q.referenceAnswer},
                         {"provider", "seed"},
                         {"notice", ""}});
    }
  }
}

}  // namespace pp
