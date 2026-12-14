// Runs AI reviews on background threads so slow model calls never block web requests.
#pragma once
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "ai/provider.hpp"
#include "db/repositories.hpp"

namespace pp {

class FeedbackService {
 public:
  static constexpr size_t kMaxQueue = 50;
  // `primary` may be null (no API key), in which case every review is offline.
  FeedbackService(Database& db, std::unique_ptr<FeedbackProvider> primary, int workers = 4);
  ~FeedbackService();

  // Queues a pending attempt. If the queue is full it is reviewed offline immediately.
  void submit(std::int64_t attemptId);
  void recoverPending();  // re-queue work that was interrupted by a restart
  std::string providerName() const { return primary_ ? primary_->name() : offline_.name(); }

 private:
  void work();
  void process(std::int64_t attemptId, bool offlineOnly);

  Database& db_;
  std::unique_ptr<FeedbackProvider> primary_;
  OfflineProvider offline_;
  std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<std::int64_t> queue_;
  bool stopping_ = false;
  std::vector<std::thread> threads_;
};

}  // namespace pp
