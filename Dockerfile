# Stage 1: build the React app into static files.
FROM node:22.22.2-bookworm-slim AS web
WORKDIR /web
COPY frontend/package.json frontend/package-lock.json ./
RUN npm ci --no-audit --no-fund
COPY frontend/ ./
RUN npm run build

# Stage 2: compile the C++ server. FetchContent downloads pinned sources from GitHub.
FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build git ca-certificates \
    libsqlite3-dev libssl-dev libcurl4-openssl-dev
WORKDIR /src
COPY backend/ ./backend/
RUN cmake -S backend -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPREPPILOT_TESTS=OFF \
    && cmake --build build --parallel 2

# Stage 3: a small runtime image with only what the server needs, running as a normal user.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl libcurl4t64 libssl3t64 libsqlite3-0 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --create-home app && mkdir -p /data && chown app /data
WORKDIR /app
COPY --from=build /src/build/preppilot ./
COPY backend/migrations ./migrations
COPY backend/seed ./seed
COPY docs/openapi.yaml ./openapi.yaml
COPY --from=web /web/dist ./web
ENV PORT=8090 DB_PATH=/data/preppilot.db MIGRATIONS_DIR=/app/migrations \
    SEED_FILE=/app/seed/questions.json WEB_DIR=/app/web OPENAPI_FILE=/app/openapi.yaml
USER app
EXPOSE 8090
HEALTHCHECK --interval=15s --timeout=3s CMD curl -fsS "http://localhost:${PORT}/api/health" || exit 1
CMD ["./preppilot"]
