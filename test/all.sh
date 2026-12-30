#!/bin/sh
# Builds for this computer and runs every test, side by side. About a minute: one of them waits for the clock.
cd "$(dirname "$0")/.." || exit 1
./build.sh host >/dev/null || exit 1
D=$(mktemp -d)
mkdir "$D/screens"
(build/ui-test "$D/screens" >"$D/ui" 2>&1 || echo "FAIL ui-test ended with $?" >>"$D/ui") &
(python3 test/run.py >"$D/run" 2>&1 || echo "FAIL run.py ended with $?" >>"$D/run") &
(sh test/wifi_test.sh >"$D/wifi" 2>&1 || echo "FAIL wifi_test.sh ended with $?" >>"$D/wifi") &
(node test/mac_test.mjs >"$D/mac" 2>&1 || echo "FAIL mac_test.mjs ended with $?" >>"$D/mac") &
wait
for t in ui run wifi mac; do echo "$t: $(grep -c ^PASS "$D/$t") pass, $(grep -c ^FAIL "$D/$t") fail"; done
echo "pictures and logs: $D"
! grep -h -A3 ^FAIL "$D/ui" "$D/run" "$D/wifi" "$D/mac"
