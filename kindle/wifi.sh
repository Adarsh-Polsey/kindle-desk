#!/bin/sh
# What the Settings page does with the Wi-Fi: wifi.sh list | on | off | join | forget
# Around real sleep: sleep | wake, which leaves it off when it was switched off. `check` ends with 0 when it is safe.
# The network's name comes in ESSID and a new password in PSK, never on a command line.
# `list` prints "on 1" and, for each network, "net <tab> name <tab> bars <tab> locked <tab> known <tab> joined".
PATH=${DESK_TEST_PATH:+$DESK_TEST_PATH:}/usr/sbin:/sbin:/usr/bin:/bin
W=com.lab126.wifid
OFF="$(cd "$(dirname "$0")" && pwd)/wifi-off" # there while it is switched off

joined() { lipc-hash-prop -n $W currentEssid 2>/dev/null | sed -n 's/^[[:space:]]*essid = "\(.*\)"$/\1/p' | head -n 1; }
state() { lipc-get-prop $W cmState 2>/dev/null; }
radio() { lipc-set-prop -i $W enable "$1"; }

# Without our firewall Amazon could send an update, which removes the jailbreak. Then the radio goes off.
safe() {
    iptables -L OUTPUT -n -v 2>/dev/null | grep DROP | grep -q wlan0 && return
    radio 0 2>/dev/null
    echo "no update block in the firewall: the Wi-Fi stays off"
    exit 4
}
switch_on() { safe; lipc-set-prop -i com.lab126.cmd wirelessEnable 1; radio 1; }

case "$1" in
list)
    [ "$(state)" = NA ] && { echo "on 0"; exit; }
    echo "on 1"
    lipc-set-prop $W scan "" 2>/dev/null
    n=0; while [ $n -lt 8 ]; do sleep 1; [ "$(lipc-get-prop $W scanState 2>/dev/null)" = idle ] && [ $n -ge 2 ] && break; n=$((n + 1)); done
    now=; [ "$(state)" = CONNECTED ] && now="$(joined)"
    # The first line is the name we are on. Not with -v, which would read a \ in it.
    { printf '%s\n' "$now"; lipc-hash-prop -n $W scanList 2>/dev/null; } | awk '
        function out() { if (name != "") printf "net\t%s\t%d\t%d\t%d\t%d\n", name, bars, locked, known, (name == now) }
        NR == 1 { now = $0; next }
        /^Hash Index/ { out(); name = ""; bars = locked = known = 0 }
        / *essid = "/ { name = $0; sub(/^[ \t]*essid = "/, "", name); sub(/"$/, "", name) }
        / *signal = \(/ { bars = $3; gsub(/[()]/, "", bars) }
        / *secured = "yes"/ { locked = 1 }
        / *known = "yes"/ { known = 1 }
        END { out() }'
    ;;
check) safe ;;
on) switch_on; rm -f "$OFF" ;;
off) radio 0; : >"$OFF" ;;
sleep) radio 0 ;;
wake) [ -f "$OFF" ] || switch_on ;;
forget) lipc-set-prop $W deleteProfile "$ESSID" ;;
join)
    safe
    if [ -n "$PSK" ]; then
        case "$ESSID$PSK" in *\"* | *\\*) exit 3 ;; esac # these two cannot be passed on
        printf '{essid = "%s", smethod = "wpa2", secured = "yes", psk = "%s", store_nw_user_pref = "yes"}\n' "$ESSID" "$PSK" |
            lipc-hash-prop $W createProfile >/dev/null 2>&1
        sleep 2
    elif [ -n "$OPEN" ]; then
        printf '{essid = "%s", smethod = "open", secured = "no", store_nw_user_pref = "yes"}\n' "$ESSID" |
            lipc-hash-prop $W createProfile >/dev/null 2>&1
        sleep 2
    fi
    lipc-set-prop $W cmConnect "$ESSID" 2>/dev/null
    n=0
    while [ $n -lt 35 ]; do
        sleep 1
        [ "$(state)" = CONNECTED ] && [ "$(joined)" = "$ESSID" ] && exit 0
        n=$((n + 1))
    done
    [ -n "$PSK$OPEN" ] && lipc-set-prop $W deleteProfile "$ESSID" # a wrong password must not stay
    exit 1
    ;;
*) echo "usage: $0 list|on|off|join|forget|sleep|wake|check"; exit 2 ;;
esac
