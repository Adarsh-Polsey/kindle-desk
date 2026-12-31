#!/bin/sh
# Runs on the Kindle: desk.sh start | stop | restart | status
# start hides Amazon's reader and gives the screen to desk; stop brings the reader back.
# `boot` is start, for S99desk: it opens nothing when a file no-boot is here, or when the last boot failed.
PATH=${DESK_TEST_PATH:+$DESK_TEST_PATH:}/usr/sbin:/sbin:/usr/bin:/bin
HERE="${DESK_HERE:-$(cd "$(dirname "$0")" && pwd)}"
DIR=${DESK_TEST_DIR:-/tmp/desk}
INIT=${DESK_TEST_PATH:-/etc/init.d}
PID=$DIR/pid
LOG=$DIR/log

WIFI_PID=$DIR-wifid.pid

# Joins a network the Kindle already knows. Its Wi-Fi program normally insists on reaching
# Amazon, which the firewall blocks: -n drops that check. Without -p the radio dozes between packets.
wifi_on() {
    sh "$HERE/wifi.sh" check || return
    [ -f $WIFI_PID ] && kill -0 "$(cat $WIFI_PID)" 2>/dev/null && return
    $INIT/wifid stop >/dev/null 2>&1
    n=0; while pidof wifid >/dev/null && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
    /usr/sbin/wifid -f -n >/dev/null 2>&1 </dev/null &
    echo $! >$WIFI_PID
    sleep 3
    sh "$HERE/wifi.sh" wake
}

# Back to the Kindle's own Wi-Fi program, with the radio off.
wifi_off() {
    lipc-set-prop -i com.lab126.wifid enable 0 2>/dev/null
    [ -f $WIFI_PID ] || return
    kill "$(cat $WIFI_PID)" 2>/dev/null
    n=0; while pidof wifid >/dev/null && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
    rm -f $WIFI_PID
    $INIT/wifid start >/dev/null 2>&1
    n=0
    while [ $n -lt 20 ]; do
        sleep 1
        lipc-set-prop -i com.lab126.wifid enable 0 2>/dev/null
        lipc-get-prop com.lab126.wifid 711 2>/dev/null | grep -q "Wireless: Off" && return
        n=$((n + 1))
    done
    echo "the Wi-Fi radio did not switch off"
}

up() { cut -d. -f1 /proc/uptime 2>/dev/null || echo 0; }

# The program, and again when it crashes. After five crashes in a row the Kindle's own reader comes back.
# `stop` ends the program with 0, which ends this too.
keep_desk() {
    crashes=0
    while [ $crashes -lt 5 ]; do
        began=$(up)
        $DIR/desk >>$LOG 2>&1 </dev/null &
        me=$!
        echo $me >$PID
        wait $me && return
        echo "it ended with $?" >>$LOG
        sleep 2
        [ "$(cat $PID 2>/dev/null)" = $me ] || return # stopped meanwhile, or started anew
        close_book # it outlives the program, and would take the buttons
        [ $(($(up) - began)) -gt 600 ] && crashes=0
        crashes=$((crashes + 1))
    done
    echo "five crashes in a row" >>$LOG
    give_back
}

running() { [ -f $PID ] && kill -0 "$(cat $PID)" 2>/dev/null; }

# Home makes it save the page.
close_book() {
    pidof reader.lua >/dev/null || return
    echo "send 102" >/proc/keypad
    n=0; while pidof reader.lua >/dev/null && [ $n -lt 8 ]; do sleep 1; n=$((n + 1)); done
    killall -TERM reader.lua 2>/dev/null
}

stop_desk() {
    close_book
    if running; then
        kill "$(cat $PID)"
        n=0; while running && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
        running && { echo "it does not stop"; exit 1; }
    fi
    rm -f $PID
}

# Everything as it was before `start`.
give_back() {
    stop_desk
    wifi_off
    lipc-set-prop com.lab126.powerd preventScreenSaver 0
    $INIT/phd start >/dev/null 2>&1
    $INIT/framework start >/dev/null 2>&1 </dev/null &
}

start_desk() {
    running && { echo "already running"; exit 0; }
    mkdir -p $DIR
    # Run from RAM: /mnt/us disappears when the Kindle goes back to USB drive mode.
    cp "$HERE/desk" $DIR/desk && chmod +x $DIR/desk || exit 1
    set -a
    [ -f "$HERE/settings" ] && . "$HERE/settings"
    set +a
    $INIT/framework stop >/dev/null 2>&1
    $INIT/phd stop >/dev/null 2>&1 # it calls Amazon every 2 seconds, day and night, and the firewall never lets it
    lipc-set-prop com.lab126.powerd preventScreenSaver 1
    cd /
    : >$LOG
    # From memory too: a script that is open would keep the Kindle from becoming a USB drive.
    cp "$HERE/desk.sh" $DIR/desk.sh
    DESK_HERE="$HERE" sh $DIR/desk.sh keep >/dev/null 2>&1 </dev/null &
    sleep 2
    wifi_on
    # Without its pid file it has given up already, and the reader is on its way: a second one must not start.
    n=0; while ! grep -q '^ready' $LOG && [ -f $PID ] && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
    if running && grep -q '^ready' $LOG; then
        echo "started"
    else
        echo "failed:"; cat $LOG
        [ -f $PID ] && give_back
        exit 1
    fi
}

boot_desk() {
    for f in "$HERE"/no-boot* "$HERE/boot-failed"; do [ -e "$f" ] && exit; done
    : >"$HERE/boot-failed" # until it is known to run
    sync
    start_desk
    sleep 30
    running && rm -f "$HERE/boot-failed"
}

case "$1" in
start) start_desk; rm -f "$HERE/boot-failed" ;;
restart) stop_desk; start_desk; rm -f "$HERE/boot-failed" ;;
boot) boot_desk ;;
keep) keep_desk ;; # only start_desk calls this
stop)
    give_back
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
