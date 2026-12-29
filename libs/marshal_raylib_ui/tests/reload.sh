#!/bin/sh
# Run under xvfb-run from the repository root after make ui.
set -eu
log=build/reload.log
ok=0
./build/marshal_raylib_ui > "$log" 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
    if [ "$ok" -ne 1 ] && [ -f "$log" ]; then
        cat "$log"
    fi
}
trap cleanup EXIT

window=$(timeout 15 xdotool search --sync --onlyvisible --pid "$pid" | head -1)
if [ -n "$window" ]; then
    xdotool windowfocus "$window"
    sleep 1
    xdotool keydown F6 sleep 0.2 keyup F6
    for attempt in $(seq 1 100); do
        if grep -Fq '[hot] reloaded #1' "$log"; then
            sleep 0.5
            kill -0 "$pid"
            ok=1
            exit 0
        fi
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.1
    done
fi
exit 1
