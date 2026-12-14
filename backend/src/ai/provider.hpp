// The pluggable AI interface. Add a new model vendor by implementing FeedbackProvider.
#pragma once
#include <functional>
#include <memory>

#include "core/models.hpp"

namespace pp {

struct Review {
  int score = 0;
  std::string summary;
  std::vector<std::string> strengths, mistakes;
  std::string betterApproach, provider, notice;

  json toJson() const {
    return {{"score", score},       {"summary", summary},           {"strengths", strengths},
            {"mistakes", mistakes}, {"betterApproach", betterApproach}, {"provider", provider},
            {"notice", notice}};
  }
};

class FeedbackProvider {
 public:
  virtual ~FeedbackProvider() = default;
  virtual Review review(const Question& question, const std::string& answer) = 0;
  virtual std::string name() const = 0;
};

// Rule-based reviewer that needs no network and no key.
class OfflineProvider : public FeedbackProvider {
 public:
  Review review(const Question& question, const std::string& answer) override;
  std::string name() const override { return "offline"; }
};

struct HttpResponse {
  long status = 0;  // 0 means the request never got a response
  std::string body;
};
// Injected so tests can run without a network.
using HttpPost = std::function<HttpResponse(const std::string& url, const std::string& apiKey,
                                            const std::string& body, long timeoutSeconds)>;
HttpResponse curlPost(const std::string& url, const std::string& apiKey, const std::string& body,
                      long timeoutSeconds);

struct AiConfig {
  std::string apiKey;
  std::string baseUrl = "https://generativelanguage.googleapis.com/v1beta/openai";
  std::string model = "gemini-4-hydrogen";
  std::string fallbackModel = "gemini-3.8-flash";
  std::string reasoningEffort = "high";  // empty = let the model decide
  long timeoutSeconds = 90;
};

// Works with any OpenAI-compatible /chat/completions endpoint (Gemini, Groq, OpenRouter, OpenAI).
class OpenAiCompatibleProvider : public FeedbackProvider {
 public:
  explicit OpenAiCompatibleProvider(AiConfig config, HttpPost post = curlPost)
      : config_(std::move(config)), post_(std::move(post)) {}
  Review review(const Question& question, const std::string& answer) override;
  std::string name() const override { return config_.model; }

 private:
  AiConfig config_;
  HttpPost post_;
};

// Parses and validates the model's reply. Throws if it is not the JSON we asked for.
Review parseModelReview(const std::string& content);

}  // namespace pp
