#!/bin/sh
# Measures the editor on the machine it runs on and prints the result as a table.
#   tools/bench.sh            crowds of scripted visitors, about two minutes
#   tools/bench.sh browser    also a model of 100,000 components in a real browser
#                             (Node 22 or newer and Playwright)
#
# Every row gets a fresh server of its own on port 8799, with its models in build/bench, so
# an editor that is already running here is left alone. The visitors come from tests/crowd.c
# on the same machine. They share its processor with the server, which can make the server
# look slower than it is, not faster. Linux only.
#   PORT=8799          another port
#   BENCH_SECONDS=10   how long each row is measured
#   NODE=node          the Node to use for the browser part
cd "$(dirname "$0")/.." || exit 1
port=${PORT:-8799}; seconds=${BENCH_SECONDS:-10}; node=${NODE:-node}
data=build/bench; table=build/bench.table; server=; bad=0

fail() { echo "FAILED: $1" >&2; exit 1; }
stop() {
    if [ -n "$server" ]; then kill "$server" 2> /dev/null; wait "$server" 2> /dev/null; server=; fi
    rm -rf "$data"
}
trap 'stop; rm -f "$table"' EXIT
trap 'exit 1' INT TERM

start() {
    stop; mkdir -p "$data"
    HOST=127.0.0.1 PORT=$port DATA_DIR=$data TRUST_PROXY=1 ./archi-server > "$data/log" 2>&1 &
    server=$!
    for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do
        sleep 0.1
        kill -0 "$server" 2> /dev/null || fail "no server on port $port: $(cat "$data/log") (PORT=... chooses another port)"
        grep -q Listening "$data/log" && return
    done
    fail "the server did not start"
}

# One number from the crowd's report: the first group of the pattern.
pick() { sed -n "s/$1/\\1/p" "$data/out"; }

# row <visitors> <models> <options for build/crowd...>
row() {
    visitors=$1 models=$2; shift 2
    echo; echo "\$ build/crowd -n $visitors -m $models $* -t $seconds"
    if [ "$files" -lt $((visitors + 3 * models + 200)) ]; then
        echo "skipped: this needs more open files than the $files allowed here (ulimit -n)"; return
    fi
    start
    build/crowd -n "$visitors" -m "$models" "$@" -t "$seconds" -p "$server" "$port" > "$data/out" 2>&1 || bad=1
    cat "$data/out"
    lost=$(pick '^still connected: [0-9]*, lost \([0-9]*\);.*'); mistakes=$(pick '.*mistakes \([0-9]*\)$'); refused=$(pick '.* \([0-9]*\) refused.*')
    wrong="lost ${lost:-?}, mistakes ${mistakes:-?}, refused ${refused:-0}"
    [ "$wrong" = "lost 0, mistakes 0, refused 0" ] && wrong=none || bad=1
    printf '| %s | %s | %s | %s | %s ms | %s ms | %s%% of a core | %s MB | %s MB/s | %s |\n' \
        "$visitors" "$models" "$(pick '^edits: \([0-9]*\)\/s sent.*')" "$(pick '^edits: [0-9]*\/s sent, \([0-9]*\)\/s arrived.*')" \
        "$(pick '.*delay median \([0-9.]*\) ms.*')" "$(pick '.*99% under \([0-9.]*\) ms.*')" \
        "$(pick '^server: \([0-9.]*\)% of a core.*')" "$(pick '^server: [0-9.]*% of a core, \([0-9]*\) MB.*')" \
        "$(pick '^on the wire: about \([0-9.]*\) MB\/s.*')" "$wrong" >> "$table"
}

if [ "$1" = browser ]; then
    "$node" -e 'process.exit(parseInt(process.versions.node) >= 22 && require.resolve("playwright") ? 0 : 1)' 2> /dev/null ||
        fail "the browser part needs Node 22 or newer and Playwright: npm install --no-save playwright && npx playwright install chromium"
fi
make -s archi-server build/crowd || fail "it does not build (sudo apt-get install gcc make libsqlite3-dev zlib1g-dev)"
ulimit -n "$(ulimit -Hn)" 2> /dev/null
files=$(ulimit -n); [ "$files" = unlimited ] && files=1000000
: > "$table"

row 1000 1 -w 1000 -e 20           # 1,000 people in one view, all moving, 20 edits a second
row 8000 1 -w 8000 -e 20           # 8,000 people, the same
row 15000 1000 -w 3750 -e 1500     # 15,000 people in 1,000 models, a quarter of them moving
row 45 1 -w 45 -e 15000            # 45 people in one model, 15,000 edits a second
row 45 1 -w 45 -e 20000            # the same with 20,000, which is about where it stops keeping up

if [ "$1" = browser ]; then
    start
    echo; echo "\$ node tests/big-model.mjs one 100000, then node tests/frames.cjs <its link>"
    ARCHI_URL=http://localhost:$port "$node" tests/big-model.mjs one 100000 > "$data/out" || bad=1
    cat "$data/out"
    "$node" tests/frames.cjs "$(grep '^http' "$data/out")" || bad=1
fi
stop

echo
echo "Machine: $(sed -n 's/^model name[^:]*: //p' /proc/cpuinfo | head -1), $(nproc) cores, $(uname -sr)"
if commit=$(git rev-parse --short HEAD 2> /dev/null); then git diff --quiet HEAD -- . || commit="$commit with local changes"; else commit="not from git"; fi
echo "Editor: $commit, every row measured for $seconds s"
echo
echo "| Visitors | Models | Edits/s sent | Arrived at each | Delay, median | 99% under | Server | Memory | On the wire | Wrong |"
echo "|---|---|---|---|---|---|---|---|---|---|"
cat "$table"
echo
echo "Delay: from sending an edit until another visitor has it."
echo "Arrived at each: edits a second that one visitor got from the others in its model. In a small"
echo "group its own are confirmed with a short reply instead, so of 45 visitors each gets 44/45."
echo "Server and Memory: the server process alone. Wrong: visitors that lost their connection,"
echo "messages about people that were decoded wrongly, and edits that the server refused."
exit $bad
