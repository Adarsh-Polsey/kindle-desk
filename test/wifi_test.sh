#!/bin/sh
# kindle/wifi.sh with stand-ins for the Kindle's own commands: the Wi-Fi may never come on without the firewall.
cd "$(dirname "$0")/.." || exit 1
D=$(mktemp -d)
mkdir "$D/bin"
cp kindle/wifi.sh "$D/wifi.sh"
export DESK_TEST_PATH="$D/bin" FAKE="$D"
cat >"$D/bin/iptables" <<'S'
#!/bin/sh
echo " 0 0 ACCEPT all -- * wlan0 0.0.0.0/0 192.168.0.0/16"
[ -f "$FAKE/firewall" ] && echo " 12 720 DROP all -- * wlan0 0.0.0.0/0 0.0.0.0/0"
exit 0
S
cat >"$D/bin/lipc-set-prop" <<'S'
#!/bin/sh
echo "$*" >>"$FAKE/did"
S
cat >"$D/bin/lipc-get-prop" <<'S'
#!/bin/sh
[ "$2" = cmState ] && echo CONNECTED || echo idle
S
cat >"$D/bin/lipc-hash-prop" <<'S'
#!/bin/sh
case "$*" in
*currentEssid*) printf 'Hash Index : 0\n    essid = "Our \\new net"\n' ;;
*scanList*) printf 'Hash Index : 0\n    essid = "Our \\new net"\n    signal = (4)\n    secured = "yes"\n    known = "yes"\nHash Index : 1\n    essid = "Cafe"\n    signal = (2)\n' ;;
esac
S
printf '#!/bin/sh\n' >"$D/bin/sleep"
chmod +x "$D/bin/"*

check() { # name, then whether
    if [ "$2" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; cat "$D/did" 2>/dev/null; bad=1; fi
}
wifi() { rm -f "$D/did"; sh "$D/wifi.sh" "$1" >"$D/out"; code=$?; }
came_on() { grep -q "enable 1\|wirelessEnable 1\|cmConnect" "$D/did"; }

for how in on wake; do
    wifi $how
    [ $code = 4 ] && ! came_on && grep -q "wifid enable 0" "$D/did"
    check "without the firewall, '$how' leaves the Wi-Fi off" $?
done
ESSID=Cafe OPEN=1 wifi join
[ $code = 4 ] && ! came_on
check "and joins nothing" $?
: >"$D/firewall"
wifi on
[ $code = 0 ] && came_on
check "with it, the Wi-Fi comes on" $?
wifi sleep
wifi wake
came_on
check "it comes back after sleep" $?
wifi off
wifi sleep
wifi wake
[ $code = 0 ] && [ ! -f "$D/did" ]
check "but not when it was switched off" $?
wifi on
wifi wake
came_on
check "until it is switched on again" $?
wifi list
[ "$(sed -n 2p "$D/out")" = "$(printf 'net\tOur \\new net\t4\t1\t1\t1')" ] && [ "$(sed -n 3p "$D/out")" = "$(printf 'net\tCafe\t2\t0\t0\t0')" ]
check "a name with a backslash is still the one we are on" $?
rm -rf "$D"
exit "${bad:-0}"
