CREATE TABLE users (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  email         TEXT    NOT NULL UNIQUE COLLATE NOCASE,
  name          TEXT    NOT NULL,
  password_hash TEXT    NOT NULL,
  created_at    INTEGER NOT NULL
);

CREATE TABLE questions (
  id               INTEGER PRIMARY KEY AUTOINCREMENT,
  slug             TEXT    NOT NULL UNIQUE,
  topic            TEXT    NOT NULL CHECK (topic IN ('DSA','OOP','DBMS','OS')),
  skill            TEXT    NOT NULL,
  kind             TEXT    NOT NULL CHECK (kind IN ('mcq','written','coding')),
  difficulty       TEXT    NOT NULL CHECK (difficulty IN ('easy','medium','hard')),
  title            TEXT    NOT NULL,
  prompt           TEXT    NOT NULL,
  options_json     TEXT    NOT NULL DEFAULT '[]',
  correct_option   INTEGER,
  rubric_json      TEXT    NOT NULL DEFAULT '[]',
  reference_answer TEXT    NOT NULL,
  starter_code     TEXT    NOT NULL DEFAULT ''
);

CREATE TABLE attempts (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id       INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
  question_id   INTEGER NOT NULL REFERENCES questions(id) ON DELETE CASCADE,
  answer        TEXT    NOT NULL,
  status        TEXT    NOT NULL CHECK (status IN ('pending','done')),
  score         INTEGER CHECK (score BETWEEN 0 AND 100),
  feedback_json TEXT,
  created_at    INTEGER NOT NULL
);

-- The dashboard and history always filter by user and sort by time.
CREATE INDEX idx_attempts_user_time ON attempts(user_id, created_at);
CREATE INDEX idx_attempts_pending ON attempts(status) WHERE status = 'pending';
