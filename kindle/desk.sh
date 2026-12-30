#!/bin/sh
# Runs on the Kindle: desk.sh start | stop | restart | status
# start hides Amazon's reader and gives the screen to desk; stop brings the reader back.
# Nothing is set to run at boot, so a restart of the Kindle also brings the reader back.
PATH=/usr/sbin:/sbin:/usr/bin:/bin
HERE="$(cd "$(dirname "$0")" && pwd)"
DIR=/tmp/desk
PID=$DIR/pid
LOG=$DIR/log

WIFI_PID=/tmp/desk-wifid.pid

# Joins a network the Kindle already knows. Its Wi-Fi program normally insists on reaching
# Amazon, which the firewall blocks: -n drops that check, -p keeps the radio awake, so the Mac can always reach us.
wifi_on() {
    iptables -L OUTPUT -n -v | grep DROP | grep -q wlan0 ||
        { echo "no update block in the firewall: Wi-Fi stays off"; return; }
    [ -f $WIFI_PID ] && kill -0 "$(cat $WIFI_PID)" 2>/dev/null && return
    /etc/init.d/wifid stop >/dev/null 2>&1
    n=0; while pidof wifid >/dev/null && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
    /usr/sbin/wifid -f -n -p >/dev/null 2>&1 </dev/null &
    echo $! >$WIFI_PID
    sleep 3
    lipc-set-prop -i com.lab126.cmd wirelessEnable 1
    lipc-set-prop -i com.lab126.wifid enable 1
}

# Back to the Kindle's own Wi-Fi program, with the radio off.
wifi_off() {
    lipc-set-prop -i com.lab126.wifid enable 0 2>/dev/null
    [ -f $WIFI_PID ] || return
    kill "$(cat $WIFI_PID)" 2>/dev/null
    n=0; while pidof wifid >/dev/null && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
    rm -f $WIFI_PID
    /etc/init.d/wifid start >/dev/null 2>&1
    n=0
    while [ $n -lt 20 ]; do
        sleep 1
        lipc-set-prop -i com.lab126.wifid enable 0 2>/dev/null
        lipc-get-prop com.lab126.wifid 711 2>/dev/null | grep -q "Wireless: Off" && return
        n=$((n + 1))
    done
    echo "the Wi-Fi radio did not switch off"
}

running() { [ -f $PID ] && kill -0 "$(cat $PID)" 2>/dev/null; }

stop_desk() {
    # An open book first: Home makes it save the page.
    if pidof reader.lua >/dev/null; then
        echo "send 102" >/proc/keypad
        n=0; while pidof reader.lua >/dev/null && [ $n -lt 8 ]; do sleep 1; n=$((n + 1)); done
        killall -TERM reader.lua 2>/dev/null
    fi
    if running; then
        kill "$(cat $PID)"
        n=0; while running && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
        running && { echo "it does not stop"; exit 1; }
    fi
    rm -f $PID
}

start_desk() {
    running && { echo "already running"; exit 0; }
    mkdir -p $DIR
    # Run from RAM: /mnt/us disappears when the Kindle goes back to USB drive mode.
    cp "$HERE/desk" $DIR/desk && chmod +x $DIR/desk || exit 1
    set -a
    [ -f "$HERE/settings" ] && . "$HERE/settings"
    set +a
    /etc/init.d/framework stop >/dev/null 2>&1
    lipc-set-prop com.lab126.powerd preventScreenSaver 1
    cd /
    # On its own, so $! is the program and not a shell around it.
    DESK_DIR=$DIR $DIR/desk >$LOG 2>&1 </dev/null &
    echo $! >$PID
    sleep 2
    wifi_on
    if running; then echo "started"; else echo "failed:"; cat $LOG; "$HERE/desk.sh" stop; exit 1; fi
}

case "$1" in
start) start_desk ;;
restart) stop_desk; start_desk ;;
stop)
    stop_desk
    wifi_off
    lipc-set-prop com.lab126.powerd preventScreenSaver 0
    /etc/init.d/framework start >/dev/null 2>&1 </dev/null &
    echo "stopped; the reader is starting"
    ;;
status)
    if running; then echo "running"; else echo "not running"; fi
    echo "wifi $(lipc-get-prop com.lab126.wifid cmState 2>/dev/null) $(ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')"
    [ -f $LOG ] && tail -n 20 $LOG
    ;;
*)
    echo "usage: $0 start|stop|restart|status"; exit 1 ;;
esac
