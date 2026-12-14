#include <algorithm>
#include <cctype>
#include <sstream>

#include "ai/provider.hpp"
#include "core/validation.hpp"

namespace pp {
namespace {

// Matches a keyword only at the start of a word, so "lock" matches "locks" but not "block".
bool mentions(const std::string& text, const std::string& keyword) {
  for (size_t pos = text.find(keyword); pos != std::string::npos; pos = text.find(keyword, pos + 1)) {
    if (pos == 0 || !std::isalnum(static_cast<unsigned char>(text[pos - 1])) ||
        !std::isalnum(static_cast<unsigned char>(keyword.front())))
      return true;
  }
  return false;
}

bool mentionsAny(const std::string& text, std::initializer_list<const char*> words) {
  return std::any_of(words.begin(), words.end(), [&](const char* w) { return mentions(text, w); });
}

}  // namespace

Review OfflineProvider::review(const Question& question, const std::string& answer) {
  const std::string text = lower(answer);
  std::istringstream stream(text);
  int words = 0;
  for (std::string word; stream >> word;) ++words;

  Review r;
  r.provider = "offline";
  r.betterApproach = question.referenceAnswer;
  r.notice = "Offline heuristic review: it checks which key ideas you mention, not whether your logic is correct.";

  int covered = 0;
  for (const auto& idea : question.rubric) {
    const bool hit = std::any_of(idea.keywords.begin(), idea.keywords.end(),
                                 [&](const std::string& k) { return mentions(text, lower(k)); });
    if (hit) {
      ++covered;
      r.strengths.push_back("Covers " + idea.name + ".");
    } else {
      r.mistakes.push_back("Does not address " + idea.name + ".");
    }
  }
  const double coverage = question.rubric.empty() ? 0.0 : static_cast<double>(covered) / question.rubric.size();
  double score = coverage * 75.0 + std::min(1.0, words / 60.0) * 15.0;

  if (question.kind == "coding") {
    // Real code has statement syntax; a sentence that merely says "for" or "return" does not.
    const bool sql = mentions(text, "select") && mentions(text, "from");
    const bool looksLikeCode = sql || answer.find_first_of("{;") != std::string::npos ||
                               (mentions(text, "def ") && mentions(text, "return"));
    if (looksLikeCode) score += 5;
    else r.mistakes.push_back("No working code found. Write the solution, not only the idea.");
    if (sql || mentions(text, "o(")) score += 5;
    else r.mistakes.push_back("State the time and space complexity, for example O(n).");
    if (!looksLikeCode) score = std::min(score, 55.0);
  } else {
    if (mentionsAny(text, {"example", "for instance", "e.g", "such as"})) score += 10;
    else r.mistakes.push_back("Add a short concrete example.");
  }

  if (words < 8) {  // too short to judge, however many keywords it contains
    score = std::min(score, 20.0);
    r.mistakes.insert(r.mistakes.begin(), "The answer is too short. Explain your reasoning in full sentences.");
  }
  r.score = std::clamp(static_cast<int>(score + 0.5), 0, 100);
  r.summary = "You covered " + std::to_string(covered) + " of " + std::to_string(question.rubric.size()) +
              " key ideas.";
  return r;
}

}  // namespace pp
