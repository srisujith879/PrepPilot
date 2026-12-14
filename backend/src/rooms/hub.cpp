#include "rooms/hub.hpp"

#include <algorithm>

#include "core/validation.hpp"

namespace pp {
namespace {

std::string dump(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

json chatJson(const ChatMessage& m) {
  return {{"id", m.id}, {"userId", m.userId}, {"name", m.userName}, {"text", m.body}, {"createdAt", m.createdAt}};
}

}  // namespace

std::string RoomHub::join(const std::string& code, const User& user, Peer* peer) {
  std::lock_guard lock(mutex_);
  Rooms rooms(db_);
  const auto room = rooms.byCode(code);
  if (!room) return "This room does not exist.";
  if (std::count_if(sessions_.begin(), sessions_.end(), [&](auto& s) { return s.second.code == code; }) >=
      static_cast<long>(kMaxConnections))
    return "Too many open connections to this room.";
  if (!rooms.join(room->id, user.id)) return "This room already has two participants.";

  sessions_[peer] = {code, room->id, user.id, user.name};
  const auto updates = rooms.updates(room->id);
  size_t bytes = 0;
  for (const auto& u : updates) bytes += u.size();
  documentBytes_[room->id] = bytes;

  json chat = json::array();
  for (const auto& m : rooms.messages(room->id, 100)) chat.push_back(chatJson(m));
  peer->send(dump({{"type", "joined"},
                   {"you", {{"id", user.id}, {"name", user.name}}},
                   {"language", room->language},
                   {"updates", updates},
                   {"chat", chat}}));
  broadcastPresence(code);
  return {};
}

void RoomHub::message(Peer* peer, const std::string& raw) {
  std::lock_guard lock(mutex_);
  const auto found = sessions_.find(peer);
  if (found == sessions_.end()) return;
  const Session session = found->second;
  if (!limiter_.allow(std::to_string(reinterpret_cast<std::uintptr_t>(peer)))) return;

  const json data = json::parse(raw, nullptr, false);
  if (!data.is_object() || !data.contains("type") || !data["type"].is_string()) return;
  const std::string type = data["type"];
  auto text = [&](const char* key) {
    return data.contains(key) && data[key].is_string() ? data[key].get<std::string>() : std::string();
  };
  Rooms rooms(db_);

  if (type == "update") {  // editor change: store it, then forward to the partner
    const std::string update = text("data");
    if (update.size() > kMaxUpdateBytes || !isBase64(update)) return;
    size_t& used = documentBytes_[session.roomId];
    if (used + update.size() > kMaxDocumentBytes) {
      peer->send(dump({{"type", "error"}, {"message", "This room's editor history is full. Start a new room."}}));
      return;
    }
    used += update.size();
    rooms.addUpdate(session.roomId, update);
    broadcast(session.code, {{"type", "update"}, {"data", update}}, peer);
  } else if (type == "awareness") {  // cursor positions: relayed, never stored
    const std::string state = text("data");
    if (state.size() > 20'000 || !isBase64(state)) return;
    broadcast(session.code, {{"type", "awareness"}, {"data", state}}, peer);
  } else if (type == "chat") {
    const std::string body = trim(text("text"));
    if (body.empty() || body.size() > 1000) return;
    const auto saved = rooms.addMessage(session.roomId, session.userId, body);
    broadcast(session.code, {{"type", "chat"}, {"message", chatJson(saved)}}, nullptr);
  } else if (type == "language") {
    const std::string value = text("value");
    if (value != "cpp" && value != "python" && value != "javascript") return;
    rooms.setLanguage(session.roomId, value);
    broadcast(session.code, {{"type", "language"}, {"value", value}}, nullptr);
  }
}

void RoomHub::leave(Peer* peer) {
  std::lock_guard lock(mutex_);
  const auto found = sessions_.find(peer);
  if (found == sessions_.end()) return;
  const std::string code = found->second.code;
  sessions_.erase(found);
  broadcastPresence(code);
}

size_t RoomHub::connections(const std::string& code) {
  std::lock_guard lock(mutex_);
  return static_cast<size_t>(
      std::count_if(sessions_.begin(), sessions_.end(), [&](auto& s) { return s.second.code == code; }));
}

void RoomHub::broadcast(const std::string& code, const json& message, const Peer* except) {
  const std::string payload = dump(message);
  for (auto& [peer, session] : sessions_)
    if (session.code == code && peer != except) peer->send(payload);
}

void RoomHub::broadcastPresence(const std::string& code) {
  json people = json::array();
  std::vector<std::int64_t> seen;
  for (const auto& [peer, s] : sessions_) {
    if (s.code != code || std::find(seen.begin(), seen.end(), s.userId) != seen.end()) continue;
    seen.push_back(s.userId);
    people.push_back({{"id", s.userId}, {"name", s.userName}});
  }
  broadcast(code, {{"type", "presence"}, {"users", people}}, nullptr);
}

}  // namespace pp
