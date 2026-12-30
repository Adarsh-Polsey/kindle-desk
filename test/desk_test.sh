#!/bin/sh
# kindle/desk.sh with stand-ins for the Kindle's own commands: one program runs, or the Kindle's own reader does.
cd "$(dirname "$0")/.." || exit 1
D=$(mktemp -d)
mkdir "$D/bin" "$D/here"
cp kindle/desk.sh kindle/wifi.sh "$D/here"
export DESK_TEST_PATH="$D/bin" DESK_TEST_DIR="$D/run" FAKE="$D"
# The program: it notes each start, and ends as the file `crash` says, or when it is told to.
cat >"$D/here/desk" <<'S'
#!/bin/sh
echo $$ >>"$FAKE/starts"
[ -f "$FAKE/crash" ] && exit 139
trap 'exit 0' TERM
echo ready
while :; do /bin/sleep 0.05; done
S
printf '#!/bin/sh\n/bin/sleep 0.2\n' >"$D/bin/sleep"
printf '#!/bin/sh\necho "framework $1" >>"$FAKE/did"\n' >"$D/bin/framework"
printf '#!/bin/sh\n[ "$1" = reader.lua ] && [ -f "$FAKE/book" ]\n' >"$D/bin/pidof"
printf '#!/bin/sh\nrm -f "$FAKE/book"\n' >"$D/bin/killall"
for f in lipc-set-prop lipc-get-prop iptables wifid; do printf '#!/bin/sh\n' >"$D/bin/$f"; done
chmod +x "$D/bin/"* "$D/here/desk"

check() { # name, then whether
    if [ "$2" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; cat "$D/starts" "$D/did" "$D/run/log" 2>/dev/null; bad=1; fi
}
desk() { sh "$D/here/desk.sh" "$1" >"$D/out" 2>&1; }
starts() { wc -l <"$D/starts" | tr -d ' '; }
alive() { a=0; for p in $(cat "$D/starts"); do kill -0 "$p" 2>/dev/null && a=$((a + 1)); done; echo $a; }
until_true() { t=0; until eval "$1"; do t=$((t + 1)); [ $t -gt 100 ] && return 1; /bin/sleep 0.1; done; }

desk start
grep -qx started "$D/out" && [ "$(alive)" = 1 ] && grep -q "framework stop" "$D/did"
check "it starts, and the Kindle's own reader stops" $?
: >"$D/book"
kill -SEGV "$(cat "$D/run/pid")" 2>/dev/null || kill -11 "$(cat "$D/run/pid")"
until_true '[ "$(starts)" = 2 ] && [ "$(alive)" = 1 ]'
check "after a crash it starts again" $?
[ ! -f "$D/book" ]
check "and the book that was open is closed" $?
kill -9 "$(cat "$D/run/pid")"
until_true 'grep -q "ended with 137" "$D/run/log"'
desk restart
/bin/sleep 1
[ "$(alive)" = 1 ] && [ "$(starts)" = 3 ]
check "a restart right after a crash leaves one of them" $?
desk stop
until_true '[ "$(alive)" = 0 ] && grep -q "framework start" "$D/did"'
check "stop gives the Kindle back" $?
/bin/sleep 0.5
[ "$(starts)" = 3 ]
check "and it stays stopped" $?
rm "$D/did"
desk start
: >"$D/crash"
kill -9 "$(cat "$D/run/pid")"
until_true 'grep -q "framework start" "$D/did"'
[ "$(starts)" = 8 ] && [ ! -f "$D/run/pid" ] && grep -q "five crashes" "$D/run/log"
check "when it only crashes, the Kindle's own reader comes back" $?
rm -rf "$D"
exit "${bad:-0}"
