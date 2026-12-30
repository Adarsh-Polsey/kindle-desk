#!/bin/bash
# <xbar.title>Kindle</xbar.title>
# <xbar.desc>The Kindle desk companion: how it is, quick things to send, and a keyboard switch.</xbar.desc>
# <swiftbar.hideAbout>true</swiftbar.hideAbout>
# <swiftbar.hideRunInTerminal>true</swiftbar.hideRunInTerminal>
# <swiftbar.hideDisablePlugin>true</swiftbar.hideDisablePlugin>
# <swiftbar.hideSwiftBar>true</swiftbar.hideSwiftBar>
#
# A SwiftBar plugin (mac/helper.sh install puts it in place). Without words it prints the menu; with
# one it does what a menu item asks. The helper refreshes it when the Kindle comes or goes.

WEB=http://localhost:9103
SELF="${SWIFTBAR_PLUGIN_PATH:-$0}"
REAL="$(readlink "$SELF" || echo "$SELF")"
APP="${REAL%/Contents/*}" # this file is inside it
MINE="$(getconf DARWIN_USER_TEMP_DIR)" # nobody else on this Mac can write there
ANSWER="${MINE}kindle-bar.answer"
AWAKE="${MINE}kindle-awake.pid"
BROWSER="Brave Browser" # or another one built on Chromium, such as "Google Chrome"

post() { curl -s -m "${3:-60}" -o "$ANSWER" -w '%{http_code}' -X POST -H "Origin: $WEB" "$WEB$1" --data-binary "$2"; }
say() { osascript -e 'on run a' -e 'display notification (item 1 of a) with title "Kindle"' -e 'end run' -- "$1" >/dev/null 2>&1; }
# Sends something to read, and says how it went.
read_it() {
    code=$(post "$1" "$2")
    if [ "$code" = 200 ]; then say "$(jq -r '.name | sub("\\.epub$"; "")' "$ANSWER") is on the Kindle"
    elif [ "$code" = 000 ]; then say "The Mac helper is not running"
    else say "Not sent: $(cat "$ANSWER")"; fi
}
send_text() {
    if [[ "$1" =~ ^https?://[^[:space:]]+$ ]]; then read_it /read "$(jq -n --arg url "$1" '{url: $url, open: true}')"
    elif [ -n "${1//[[:space:]]/}" ]; then read_it /read "$(jq -n --arg text "$1" '{text: $text, open: true}')"
    else say "There is nothing to send"; fi
}
awake() { [ -f "$AWAKE" ] && [[ "$(ps -o comm= -p "$(cat "$AWAKE")" 2>/dev/null)" = *caffeinate ]]; }

case "$1" in
key)
    press() { post /kindle "$(jq -n --arg key "$1" '{do: "type", key: $key}')" 5 >/dev/null; }
    screen() { curl -s -m 2 "$WEB/state" | jq -r .kindle.screen; }
    case "$(screen)" in
    "A book") # it knows only the Kindle's own buttons: close it first
        [ "$2" = b ] && exit
        press home
        for _ in 1 2 3 4 5 6 7 8 9 10; do [ "$(screen)" = "A book" ] || break; sleep 1; done
        [ "$2" = h ] && exit ;;
    Todo) press home ;; # a task may be half typed, and would take the letter
    esac
    press "$2"
    exit ;;
focus) post /kindle "$([ "$2" = stop ] && echo '{"do":"focus","stop":true}' || echo '{"do":"focus"}')" 5 >/dev/null; sleep 0.4; exit ;;
keys) open "$APP" --args keys; exit ;;
clip) send_text "$(pbpaste)"; exit ;;
tab)
    pgrep -xq "$BROWSER" || { say "${BROWSER% Browser} is not open"; exit; } # asking it would start it
    url=$(osascript -e "tell application \"$BROWSER\" to get URL of active tab of front window" 2>/dev/null)
    if [ -n "$url" ]; then send_text "$url"; else say "${BROWSER% Browser} has no page open, or may not be asked"; fi
    exit ;;
file)
    f=$(osascript -e 'tell me to activate' -e 'POSIX path of (choose file with prompt "Send to the Kindle")' 2>/dev/null) || exit
    read_it "/send?open&name=$(jq -rn --arg n "$(basename "$f")" '$n | @uri')" "@$f"
    exit ;;
task)
    t=$(osascript -e 'tell me to activate' -e 'text returned of (display dialog "A task, or a reminder such as: Tea in 10m, Bank at 18:30" default answer "" with title "Kindle" buttons {"Cancel", "Add"} default button "Add")' 2>/dev/null) || exit
    if [[ "$t" =~ (^|[[:space:]])(in|at)[[:space:]]+[0-9][0-9:]*[[:space:]]*(am|pm|h|hr|hours?|m|mins?|minutes?|h[0-9]+)?\.?$ ]]; then # the Kindle keeps those
        code=$(post /kindle "$(jq -n --arg text "$t" '{do: "remind", text: $text}')" 8)
        [ "$code" = 204 ] && { say "Reminder set: $t"; exit; }
        [ "$code" = 000 ] || { say "Not set: $(cat "$ANSWER")"; exit; }
    fi
    code=$(post /change "$(jq -n --arg text "$t" '{do: "quick", text: $text}')" 5)
    [ "$code" = 204 ] || say "Not added: $(cat "$ANSWER")"
    exit ;;
awake)
    if awake; then kill "$(cat "$AWAKE")"; rm -f "$AWAKE"; else nohup caffeinate -i >/dev/null 2>&1 & echo $! >"$AWAKE"; fi
    exit ;;
esac

# What comes from the Kindle is only shown: SwiftBar would run what stands behind a "|".
shown() { tr -d '|\n' <<<"$1"; }

item() { # title, options, then what to do
    local title="$1" more="$2" n=1 p=""
    shift 2
    for a in "$@"; do p="$p param$n='$a'"; n=$((n + 1)); done
    echo "$title | $more bash='$SELF'$p terminal=false refresh=true"
}

now=$(curl -s -m 2 "$WEB/state")
here=$(jq -r '.kindle.here' <<<"$now" 2>/dev/null)
if [ "$here" = true ]; then
    focus=$(jq -r .kindle.focus <<<"$now"); left=$(jq -r ".kindle.minutes | numbers" <<<"$now")
    case "$focus" in
    work) echo "$left | sfimage=timer" ;;
    break) echo "$left | sfimage=cup.and.saucer.fill" ;;
    paused) echo "$left | sfimage=pause.circle" ;;
    ready) echo "Ready? | sfimage=timer" ;;
    *) echo "| sfimage=book.closed.fill" ;;
    esac
    echo "---"
    shown "$(jq -r '.kindle | "\(.battery)%\(if .charging then ", charging" else "" end)\(if .screen == "" then "" else ", showing \(.screen)" end)"' <<<"$now")"; echo
    echo "---"
    case "$focus" in
    work | break) item "Pause focus, $left min left" "sfimage=pause.circle shortcut=CTRL+OPTION+F" focus ;;
    paused) item "Go on, $left min left" "sfimage=play.circle shortcut=CTRL+OPTION+F" focus ;;
    ready) item "Start the next round" "sfimage=play.circle shortcut=CTRL+OPTION+F" focus ;;
    *) item "Focus for $left minutes" "sfimage=timer shortcut=CTRL+OPTION+F" focus ;;
    esac
    [ "$focus" = off ] || item "Stop focus" "sfimage=stop.circle" focus stop
    item "Type on the Kindle" "sfimage=keyboard shortcut=CTRL+OPTION+K" keys
    item "New task or reminder…" "sfimage=checkmark.circle shortcut=CTRL+OPTION+N" task
    echo "---"
    item "Send what I copied" "sfimage=doc.on.clipboard" clip
    item "Send this ${BROWSER% Browser} page" "sfimage=safari" tab
    item "Send a file…" "sfimage=doc" file
    echo "---"
    echo "Show on the Kindle | sfimage=rectangle.portrait"
    item "--Turn it" "" key turn
    for i in Home:h Dock:d Todo:t Focus:f Claude:c Read:r "Last book:b" Games:g Settings:s; do item "--${i%:*}" "" key "${i#*:}"; done
else
    echo "| sfimage=book.closed sfcolor=gray"
    echo "---"
    if [ -n "$now" ]; then echo "The Kindle is asleep or away"; else echo "The Mac helper is not running"; fi
    echo "---"
    [ -n "$now" ] && item "New task…" "sfimage=checkmark.circle shortcut=CTRL+OPTION+N" task
fi
echo "---"
echo "Open the console | sfimage=macwindow href=$WEB"
echo "Open my todo | sfimage=checklist href=$WEB/todo"
awake && on="checked=true" || on=""
item "Keep this Mac awake" "$on" awake
