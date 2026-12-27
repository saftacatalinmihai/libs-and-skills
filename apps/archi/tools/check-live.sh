#!/bin/sh
# Checks a running server from outside: page, files, new model, snapshot and live connection.
# The model it makes stays empty, so the server clears it away by itself.
#   tools/check-live.sh https://archi.example.org
base=${1:-http://127.0.0.1:8788}; base=${base%/}
work=$(mktemp -d) || exit 1
trap 'rm -rf "$work"' EXIT
fail() { echo "FAILED: $1"; exit 1; }
get() { curl -sS --max-time 20 "$@"; }

get -D "$work/head" "$base/" > "$work/page" || fail "no answer from $base"
grep -q /js/app.js "$work/page" && grep -qi '^content-security-policy' "$work/head" || fail "the page is not the editor: $(head -1 "$work/head")"
echo "ok  page"
script=$(sed -n 's/.*src="\([^"]*app\.js\)".*/\1/p' "$work/page")
get --compressed "$base$script" | grep -q createCanvas || fail "$script does not arrive"
get -o /dev/null -w '%{content_type}' "$base/presence.wasm" | grep -q '^application/wasm' || fail "presence.wasm has the wrong content type"
echo "ok  files"
get -X POST "$base/api/models" > "$work/model"
id=$(sed -n 's/.*"id":"\([^"]*\)".*/\1/p' "$work/model"); key=$(sed -n 's/.*"edit":"\([^"]*\)".*/\1/p' "$work/model")
[ -n "$key" ] || fail "no new model: $(head -c 300 "$work/model")"
echo "ok  new model"
get --compressed -H "Authorization: Bearer $key" "$base/api/models/$id/snapshot" | grep -q '^{"version"' || fail "the snapshot did not arrive. Does the proxy pass the Authorization header on, and leave Content-Encoding alone?"
echo "ok  snapshot"
# The connection stays open once it is a WebSocket, so curl is stopped after 3 seconds.
curl -sS --http1.1 --max-time 3 -D "$work/live" -o /dev/null -H "Connection: Upgrade" -H "Upgrade: websocket" -H "Sec-WebSocket-Version: 13" \
	-H "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==" "$base/api/models/$id/socket" 2> /dev/null
grep -q ' 101' "$work/live" && grep -qi 's3pPLMBiTxaQ9kYGzzhZRbK+xOo=' "$work/live" || fail "the live connection did not open. Does the proxy pass WebSocket upgrades on? $(head -1 "$work/live")"
echo "ok  live connection"
