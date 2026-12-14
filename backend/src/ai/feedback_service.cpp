#include "ai/feedback_service.hpp"

#include "core/log.hpp"

namespace pp {

FeedbackService::FeedbackService(Database& db, std::unique_ptr<FeedbackProvider> primary, int workers)
    : db_(db), primary_(std::move(primary)) {
  for (int i = 0; i < workers; ++i) threads_.emplace_back([this] { work(); });
}

FeedbackService::~FeedbackService() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
  }
  ready_.notify_all();
  for (auto& thread : threads_) thread.join();
}

void FeedbackService::submit(std::int64_t attemptId) {
  {
    std::lock_guard lock(mutex_);
    if (queue_.size() < kMaxQueue) {
      queue_.push_back(attemptId);
      ready_.notify_one();
      return;
    }
  }
  process(attemptId, true);
}

void FeedbackService::recoverPending() {
  for (auto id : Attempts(db_).pendingIds()) submit(id);
}

void FeedbackService::work() {
  while (true) {
    std::int64_t id;
    {
      std::unique_lock lock(mutex_);
      ready_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (stopping_) return;  // unfinished attempts stay pending and are recovered on restart
      id = queue_.front();
      queue_.pop_front();
    }
    try {
      process(id, false);
    } catch (const std::exception& e) {
      log::error("feedback worker failed", {{"attempt", id}, {"error", e.what()}});
    }
  }
}

void FeedbackService::process(std::int64_t attemptId, bool offlineOnly) {
  Attempts attempts(db_);
  const auto attempt = attempts.byId(attemptId);
  if (!attempt || attempt->status != "pending") return;
  const auto question = Questions(db_).byId(attempt->questionId);
  if (!question) return;

  Review review;
  if (primary_ && !offlineOnly) {
    try {
      review = primary_->review(*question, attempt->answer);
    } catch (const std::exception& e) {
      log::warn("AI provider failed, using offline review", {{"error", e.what()}});
      review = offline_.review(*question, attempt->answer);
      review.notice = "The AI service was unavailable, so this is an offline heuristic review.";
    }
  } else {
    review = offline_.review(*question, attempt->answer);
  }
  attempts.complete(attemptId, review.score, review.toJson());
}

}  // namespace pp
