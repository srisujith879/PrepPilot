#!/usr/bin/env bash
# Checks that your AI key and models answer. Usage: ./scripts/check-ai.sh
set -euo pipefail
cd "$(dirname "$0")/.."
if [ -f .env ]; then set -a; . ./.env; set +a; fi
[ -n "${AI_API_KEY:-}" ] || { echo "AI_API_KEY is empty. Add it to .env"; exit 1; }
base="${AI_BASE_URL:-https://generativelanguage.googleapis.com/v1beta/openai}"
for model in "${AI_MODEL:-gemini-4-hydrogen}" "${AI_FALLBACK_MODEL:-gemini-3.8-flash}"; do
  code=$(curl -sS -o /tmp/preppilot-ai.txt -w '%{http_code}' --max-time 90 "$base/chat/completions" \
    -H "Authorization: Bearer $AI_API_KEY" -H 'Content-Type: application/json' \
    -d "{\"model\":\"$model\",\"messages\":[{\"role\":\"user\",\"content\":\"Reply with OK\"}]}" || true)
  if [ "$code" = 200 ]; then echo "$model: working"; else echo "$model: HTTP $code"; head -c 400 /tmp/preppilot-ai.txt; echo; fi
done
