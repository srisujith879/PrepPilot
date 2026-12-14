#include "core/rate_limiter.hpp"

#include <algorithm>

namespace pp {

bool RateLimiter::allow(const std::string& key, Clock::time_point now) {
  std::lock_guard lock(mutex_);
  // Keep memory bounded: drop buckets that have fully refilled (they carry no information).
  if (buckets_.size() > 10000) {
    std::erase_if(buckets_, [&](const auto& item) {
      return std::chrono::duration<double>(now - item.second.updated).count() * refill_ >= capacity_;
    });
  }
  auto [it, inserted] = buckets_.try_emplace(key, Bucket{capacity_, now});
  Bucket& bucket = it->second;
  const double elapsed = std::max(0.0, std::chrono::duration<double>(now - bucket.updated).count());
  bucket.tokens = std::min(capacity_, bucket.tokens + elapsed * refill_);
  bucket.updated = now;
  if (bucket.tokens < 1.0) return false;
  bucket.tokens -= 1.0;
  return true;
}

}  // namespace pp
