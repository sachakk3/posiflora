#!/usr/bin/env bash
# Demonstrates: two concurrent imports of the same file against an empty DB
# leave exactly one order, with one 201 (created) and one 200 (already existed).
#
# Usage:
#   make reset            # start from an empty DB
#   make run-api &        # start the API on :8080 (DEBUG_FAILURES optional)
#   scripts/demo-concurrent-import.sh
set -euo pipefail

API="${API:-http://localhost:8080}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FILE="$ROOT/fixtures/marketplace-order.json"

echo "== GET /api/orders (before) =="
curl -s "$API/api/orders"; echo

tmp="$(mktemp -d)"
echo "== firing two concurrent imports =="
curl -s -o "$tmp/a.body" -w '%{http_code}' -X POST "$API/api/orders/import" \
  -H 'Content-Type: application/json' --data-binary @"$FILE" > "$tmp/a.code" &
curl -s -o "$tmp/b.body" -w '%{http_code}' -X POST "$API/api/orders/import" \
  -H 'Content-Type: application/json' --data-binary @"$FILE" > "$tmp/b.code" &
wait

echo "request A: HTTP $(cat "$tmp/a.code")  $(cat "$tmp/a.body")"
echo "request B: HTTP $(cat "$tmp/b.code")  $(cat "$tmp/b.body")"

echo "== GET /api/orders (after) =="
curl -s "$API/api/orders"; echo
echo "expect: exactly one order; exactly one 201 and one 200"
rm -rf "$tmp"
