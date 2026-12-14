// Live interview rooms: who is connected and how messages are relayed.
// It knows nothing about Crow, so it can be tested with fake peers.
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>

#include "core/rate_limiter.hpp"
#include "db/repositories.hpp"

namespace pp {

class Peer {
 public:
  virtual ~Peer() = default;
  virtual void send(const std::string& text) = 0;  // must be safe to call from any thread
};

class RoomHub {
 public:
  static constexpr size_t kMaxConnections = 4;          // two people, each may have two tabs
  static constexpr size_t kMaxDocumentBytes = 2'000'000;  // cap on stored editor history
  static constexpr size_t kMaxUpdateBytes = 200'000;

  explicit RoomHub(Database& db) : db_(db) {}

  // Returns an empty string on success, otherwise the reason the user cannot join.
  std::string join(const std::string& code, const User& user, Peer* peer);
  void message(Peer* peer, const std::string& raw);
  void leave(Peer* peer);
  size_t connections(const std::string& code);

 private:
  struct Session {
    std::string code;
    std::int64_t roomId = 0, userId = 0;
    std::string userName;
  };
  void broadcast(const std::string& code, const json& message, const Peer* except);
  void broadcastPresence(const std::string& code);

  Database& db_;
  std::mutex mutex_;
  std::unordered_map<Peer*, Session> sessions_;
  std::unordered_map<std::int64_t, size_t> documentBytes_;
  RateLimiter limiter_{300, 100};  // messages per connection: burst 300, then 100/second
};

}  // namespace pp
