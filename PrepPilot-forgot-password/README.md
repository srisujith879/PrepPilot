# PrepPilot

A developer interview-preparation platform: practise coding and CS-fundamentals questions, get AI
feedback, track weak topics, and run a two-person mock interview in a shared live editor.

## Problem

Students preparing for internships solve questions alone. They rarely learn *why* an answer is weak,
cannot see which subjects they are neglecting, and get little practice explaining code to another
person. PrepPilot puts those three things in one app.

## Screenshots

| Dashboard with replayable skill radar | Live mock interview |
|---|---|
| ![Dashboard](docs/screenshots/02-dashboard.png) | ![Live room](docs/screenshots/06-live-room.png) |

| Feedback on an answer | Mobile, dark theme |
|---|---|
| ![Feedback](docs/screenshots/05-feedback.png) | ![Mobile](docs/screenshots/08-mobile-dark.png) |

More: `01-sign-in.png`, `03-questions.png`, `04-command-palette.png`, `07-live-room-dark.png`.

## Quick start

You need [Docker Desktop](https://www.docker.com/products/docker-desktop/) running.

```bash
cp .env.example .env        # optional: add your AI key and a JWT secret
docker compose up --build   # the first build takes several minutes
```

Open **http://localhost:8090**. Stop with `Ctrl+C`, or `docker compose down`.
`docker compose down -v` also deletes the database.

| Demo account | Password |
|---|---|
| `demo@preppilot.dev` (with 12 days of sample history) | `DemoPass123!` |
| `partner@preppilot.dev` (second person for rooms) | `DemoPass123!` |

### Turning on AI feedback

1. Create a free key at https://aistudio.google.com/apikey.
2. Put it in `.env` as `AI_API_KEY=...`.
3. Check it: `./scripts/check-ai.sh`
4. Restart: `docker compose up`.

The default model is `gemini-4-hydrogen`, with `gemini-3.8-flash` as fallback. If both fail (no key,
quota used up, network down) a rule-based offline reviewer answers, and the UI says so.
On Google's free tier your prompts and answers may be used to improve Google's products, so do not
paste anything private. Model names change over time; update `AI_MODEL` if one is retired.
Any OpenAI-compatible service works by changing `AI_BASE_URL` and `AI_MODEL`.

## Run without Docker

All commands run from the project folder. You need Git, CMake 3.24+, a C++20 compiler and Node 22.22.2+.

**macOS**

```bash
xcode-select --install
brew install cmake ninja openssl@3 node@22
export PATH="$(brew --prefix node@22)/bin:$PATH"
(cd frontend && npm ci && npm run build)
cmake -S backend -B build -G Ninja -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"
cmake --build build
./build/preppilot
```

**Linux (Ubuntu 24.04)**

```bash
sudo apt update && sudo apt install -y build-essential cmake ninja-build git \
  libsqlite3-dev libssl-dev libcurl4-openssl-dev
# install Node 22 from https://nodejs.org or with nvm
(cd frontend && npm ci && npm run build)
cmake -S backend -B build -G Ninja
cmake --build build
./build/preppilot
```

**Windows**: use Docker Desktop, or install WSL2 (`wsl --install -d Ubuntu-24.04`) and follow the
Linux steps inside it. A native MSVC build is not supported.

The manual run does not read `.env`. Export the variables first: `set -a; source .env; set +a`.

For frontend development with hot reload, keep the server running and start `npm run dev` in
`frontend/` (http://localhost:5173).

### Forgot password by email

"Forgot password?" on the sign-in page emails a 6-digit code. It expires after 10 minutes, works once,
and locks after 5 wrong tries. Only a hash of the code is stored. The answer is the same whether or not
the email has an account. Emails go through [Brevo](https://www.brevo.com)'s HTTPS API, because Render's
free plan blocks SMTP.

1. Create a free Brevo account and verify a sender address (Senders, Domains & Dedicated IPs).
2. Create an API key (SMTP & API, then API Keys).
3. Set `BREVO_API_KEY` and `EMAIL_FROM` (the verified sender) in `.env` or in Render's Environment tab.

Without them the app still runs, but no emails are sent. Signed-in sessions stay valid after a reset
until their 12-hour token expires.

## Architecture

```mermaid
flowchart LR
  subgraph Browser
    UI[React + TypeScript]
    Y[Yjs shared document]
  end
  subgraph Server["C++20 / Crow, one process"]
    MW[Logging, security headers, rate limit]
    REST[REST routes]
    WS[WebSocket room hub]
    Q[Review queue + 4 workers]
    DAL[Repositories, prepared statements]
  end
  DB[(SQLite, WAL)]
  AI[AI API, OpenAI-compatible]
  OFF[Offline reviewer]
  UI -- HTTPS + JWT --> MW --> REST
  Y <-- WebSocket --> WS
  REST --> DAL
  WS --> DAL
  REST -- enqueue --> Q
  Q --> AI
  Q -. on failure .-> OFF
  Q --> DAL
  DAL --> DB
```

**Why reviews are asynchronous.** A model can take many seconds. If a request thread waited, other
users on that thread would stall. So the server stores the attempt as `pending`, replies `202`, and a
worker thread fills in the review while the browser polls. Pending work is re-queued after a restart.

## Features

- Register and sign in (Argon2id password hashing, JWT access tokens)
- 32 questions across DSA, OOP, DBMS and OS: multiple choice, written and coding
- Feedback with score, strengths, mistakes and a better approach
- Dashboard: streaks, accuracy by topic, 8-skill radar with a two-week replay, 12-week activity, next-question suggestions
- Live room: shared CodeMirror editor with partner cursors, chat, language switch, reconnect, saved history, two-person limit
- Command palette (`Ctrl/Cmd+K`), shortcuts (`g d`, `g q`, `g r`, `t`, `?`, `Ctrl/Cmd+Enter`)
- Light and dark themes, responsive layout, keyboard support, reduced-motion support

Submitted code is **reviewed, not executed**. Running untrusted code safely needs a sandbox.

## Tech stack

| Choice | Version | Reason |
|---|---|---|
| C++20 | GCC 13 / Clang | Builds on existing skill |
| Crow | 1.3.5 | Small HTTP and WebSocket framework |
| Asio | 1.36.0 | Networking layer Crow uses |
| SQLite | system | No separate database server to run |
| nlohmann/json | 3.12.0 | Readable JSON handling |
| jwt-cpp | 0.7.2 | Tested JWT library instead of hand-written crypto |
| Argon2 reference | 20190702 | Memory-hard password hashing |
| libcurl, OpenSSL | system | HTTPS calls, secure random, HMAC |
| Catch2 | 3.16.1 | Concise unit tests |
| React / TypeScript / Vite | 19.3.1 / 5.9.3 / 8.4.2 | Typed UI with a fast build |
| React Router | 7.18.7 | Client-side pages |
| Motion | 15.0.2 | Radar and feedback animation |
| CodeMirror 6 | 6.0.2 | Accessible, extensible code editor |
| Yjs + y-codemirror.next | 13.6.33 / 0.3.6 | Conflict-free concurrent editing |
| Vitest | 5.1.2 | Frontend tests |
| Plain CSS tokens | | A small custom design system, no UI kit |

## API overview

Full specification: [`docs/openapi.yaml`](docs/openapi.yaml), also served at `/api/openapi.yaml`
(paste it into https://editor.swagger.io).

| Method and path | Purpose |
|---|---|
| `GET /api/health` | Status and AI provider |
| `POST /api/auth/register`, `POST /api/auth/login`, `GET /api/auth/me` | Accounts |
| `GET /api/questions`, `GET /api/questions/{id}` | Question bank |
| `POST /api/questions/{id}/attempts` | Submit (201 graded, or 202 pending) |
| `GET /api/attempts`, `GET /api/attempts/{id}` | History and polling |
| `GET /api/dashboard?tzOffset=330` | Analytics |
| `GET /api/rooms`, `POST /api/rooms`, `GET /api/rooms/{code}` | Rooms |
| `WS /ws/room?code=...` | Live editor and chat |

## Tests

```bash
cmake --build build && ctest --test-dir build --output-on-failure   # backend unit tests
(cd frontend && npm test)                                          # frontend tests

# API tests: start the server with a throwaway database, then in another terminal
DB_PATH=/tmp/test.db ./build/preppilot
node --test tests/api/api.test.mjs
```

The API tests use up the sign-in rate limit, so restart the server before running them again.
GitHub Actions (`.github/workflows/ci.yml`) runs all of this and builds the Docker image on every push.

## Deploy to Render

1. Push this folder to a GitHub repository (`.env` is ignored by Git).
2. In Render: **New > Blueprint**, select the repository. `render.yaml` is picked up.
3. Enter `AI_API_KEY` when asked (or leave empty).
4. Open the service URL and check `/api/health`.
5. In the logs, look at `ip` and `forwardedFor` for one of your requests. `PROXY_HOPS` should be the
   position of your own public IP counted from the right. If it is wrong, many users share one rate limit.

On Render's free plan the disk is temporary: the database is reset on redeploys and restarts (the demo
data is recreated), and the service sleeps when idle. Use a paid disk or a hosted database for real users.
Set `SEED_DEMO=false` if the public demo password is not acceptable.

## Known limitations

- One server process only: rooms and rate limits live in memory.
- Tokens cannot be revoked before they expire (12 hours); they are kept in `localStorage`.
- No email verification or password reset.
- The offline reviewer matches ideas by keyword; it cannot judge correctness.
- A room's editor history is capped at about 2 MB; there is no compaction yet.
- Crow reads a whole request before the 64 KB check, so a public deployment should also cap size at a proxy.

## What I learned / future work

<!-- Rewrite this section in your own words after you have read and changed the code. -->

- Slow external calls belong on background workers, with a fallback when they fail.
- CRDTs let two people type at once without the server resolving conflicts.
- Security is layered: hashing, token checks, prepared statements, path checks, rate limits.

Next: sandboxed code execution, PostgreSQL, Redis pub/sub for several instances, refresh tokens,
editor-history compaction.

## License

MIT
