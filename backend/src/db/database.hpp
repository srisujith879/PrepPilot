// Thin RAII wrapper over SQLite: every query is a prepared statement with bound values.
#pragma once
#include <sqlite3.h>

#include <cstdint>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>

namespace pp {

struct DbError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Statement {
 public:
  Statement(sqlite3* db, const std::string& sql);
  ~Statement();
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  void bind(int index, std::int64_t value);
  void bind(int index, int value) { bind(index, static_cast<std::int64_t>(value)); }
  void bind(int index, const std::string& value);
  void bind(int index, const char* value) { bind(index, std::string(value)); }
  template <typename T>
  void bind(int index, const std::optional<T>& value) {
    if (value) bind(index, *value);
    else check(sqlite3_bind_null(stmt_, index));
  }

  bool step();  // true while there is a row to read
  std::int64_t integer(int column) const;
  std::string text(int column) const;
  std::optional<std::int64_t> optionalInteger(int column) const;

 private:
  void check(int code) const;
  sqlite3* db_;
  sqlite3_stmt* stmt_ = nullptr;
};

// One connection shared by all threads and guarded by a mutex. SQLite allows a
// single writer anyway, so this is simple and correct at this project's scale.
class Database {
 public:
  explicit Database(const std::string& path);
  ~Database();
  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  // Hold this lock for as long as a Statement is alive.
  std::unique_lock<std::recursive_mutex> lock() { return std::unique_lock(mutex_); }
  sqlite3* handle() { return db_; }
  std::int64_t lastInsertId() { return sqlite3_last_insert_rowid(db_); }
  void exec(const std::string& sql);  // trusted SQL only (migrations, BEGIN/COMMIT)

  template <typename... Args>
  void run(const std::string& sql, const Args&... args) {
    auto guard = lock();
    Statement st(db_, sql);
    int index = 1;
    (st.bind(index++, args), ...);
    while (st.step()) {
    }
  }

  // Applies every *.sql file in `dir` that has not run yet, in filename order.
  int migrate(const std::string& dir);

 private:
  sqlite3* db_ = nullptr;
  std::recursive_mutex mutex_;
};

// Rolls back automatically unless commit() is reached (for example on an exception).
class Transaction {
 public:
  explicit Transaction(Database& db) : db_(db), guard_(db.lock()) { db_.exec("BEGIN IMMEDIATE"); }
  ~Transaction() {
    if (!done_) sqlite3_exec(db_.handle(), "ROLLBACK", nullptr, nullptr, nullptr);
  }
  void commit() {
    db_.exec("COMMIT");
    done_ = true;
  }

 private:
  Database& db_;
  std::unique_lock<std::recursive_mutex> guard_;
  bool done_ = false;
};

}  // namespace pp
