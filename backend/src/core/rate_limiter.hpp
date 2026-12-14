// Token bucket: allows short bursts but caps the sustained request rate per key.
#pragma once
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_map>

namespace pp {

class RateLimiter {
 public:
  using Clock = std::chrono::steady_clock;
  RateLimiter(double capacity, double refillPerSecond) : capacity_(capacity), refill_(refillPerSecond) {}
  bool allow(const std::string& key, Clock::time_point now = Clock::now());

 private:
  struct Bucket {
    double tokens;
    Clock::time_point updated;
  };
  double capacity_, refill_;
  std::mutex mutex_;
  std::unordered_map<std::string, Bucket> buckets_;
};

}  // namespace pp
