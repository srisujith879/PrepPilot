#include "db/database.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace pp {

Statement::Statement(sqlite3* db, const std::string& sql) : db_(db) {
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK)
    throw DbError(std::string("prepare failed: ") + sqlite3_errmsg(db_));
}

Statement::~Statement() { sqlite3_finalize(stmt_); }

void Statement::check(int code) const {
  if (code != SQLITE_OK) throw DbError(std::string("bind failed: ") + sqlite3_errmsg(db_));
}

void Statement::bind(int index, std::int64_t value) { check(sqlite3_bind_int64(stmt_, index, value)); }

void Statement::bind(int index, const std::string& value) {
  check(sqlite3_bind_text(stmt_, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT));
}

bool Statement::step() {
  const int code = sqlite3_step(stmt_);
  if (code == SQLITE_ROW) return true;
  if (code == SQLITE_DONE) return false;
  throw DbError(std::string("query failed: ") + sqlite3_errmsg(db_));
}

std::int64_t Statement::integer(int column) const { return sqlite3_column_int64(stmt_, column); }

std::string Statement::text(int column) const {
  const auto* data = sqlite3_column_text(stmt_, column);
  if (!data) return {};
  return {reinterpret_cast<const char*>(data), static_cast<size_t>(sqlite3_column_bytes(stmt_, column))};
}

std::optional<std::int64_t> Statement::optionalInteger(int column) const {
  if (sqlite3_column_type(stmt_, column) == SQLITE_NULL) return std::nullopt;
  return integer(column);
}

Database::Database(const std::string& path) {
  if (path != ":memory:") {
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent);
  }
  if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
    const std::string message = sqlite3_errmsg(db_);
    sqlite3_close(db_);
    throw DbError("cannot open database: " + message);
  }
  sqlite3_busy_timeout(db_, 5000);
  exec("PRAGMA foreign_keys = ON");
  exec("PRAGMA journal_mode = WAL");
}

Database::~Database() { sqlite3_close(db_); }

void Database::exec(const std::string& sql) {
  auto guard = lock();
  char* error = nullptr;
  if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error) != SQLITE_OK) {
    const std::string message = error ? error : "unknown error";
    sqlite3_free(error);
    throw DbError("exec failed: " + message);
  }
}

int Database::migrate(const std::string& dir) {
  exec("CREATE TABLE IF NOT EXISTS schema_migrations (name TEXT PRIMARY KEY, applied_at INTEGER NOT NULL)");
  std::vector<std::filesystem::path> files;
  for (const auto& entry : std::filesystem::directory_iterator(dir))
    if (entry.path().extension() == ".sql") files.push_back(entry.path());
  std::sort(files.begin(), files.end());
  if (files.empty()) throw DbError("no migrations found in " + dir);

  int applied = 0;
  for (const auto& file : files) {
    const std::string name = file.filename().string();
    Transaction tx(*this);
    {
      Statement seen(db_, "SELECT 1 FROM schema_migrations WHERE name = ?");
      seen.bind(1, name);
      if (seen.step()) continue;
    }
    std::ifstream input(file);
    std::stringstream sql;
    sql << input.rdbuf();
    exec(sql.str());
    run("INSERT INTO schema_migrations (name, applied_at) VALUES (?, ?)", name,
        static_cast<std::int64_t>(std::time(nullptr)));
    tx.commit();
    ++applied;
  }
  return applied;
}

}  // namespace pp
