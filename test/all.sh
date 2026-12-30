#!/bin/sh
# Builds for this computer and runs every test, side by side. About a minute: one of them waits for the clock.
cd "$(dirname "$0")/.." || exit 1
./build.sh host >/dev/null || exit 1
D=$(mktemp -d)
mkdir "$D/screens"

suite() { # name, command...
    name=$1 && shift
    "$@" >"$D/$name" 2>&1 &
    p=$!
    (sleep 180 && kill $p && echo "FAIL $name took too long" >>"$D/$name") >/dev/null 2>&1 &
    limit=$!
    wait $p || echo "FAIL $name ended with $?" >>"$D/$name"
    pkill -P $limit 2>/dev/null
    kill $limit 2>/dev/null
}

suite ui build/ui-test "$D/screens" &
suite run python3 test/run.py &
suite wifi sh test/wifi_test.sh &
suite desk sh test/desk_test.sh &
suite mac node test/mac_test.mjs &
wait
for t in ui run wifi desk mac; do echo "$t: $(grep -c ^PASS "$D/$t") pass, $(grep -c ^FAIL "$D/$t") fail"; done
echo "pictures and logs: $D"
for t in ui run wifi desk mac; do
    if grep -q ^FAIL "$D/$t"; then
        bad=1
        echo "--- $t" && grep -A3 ^FAIL "$D/$t" && echo "..." && tail -n 15 "$D/$t"
    fi
done
[ -z "$bad" ]
