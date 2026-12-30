#!/bin/sh
# The Mac side: helper.sh install | remove | restart | status | run
# install: the helper runs now and at every login, the Kindle menu goes into SwiftBar, and the small
#          "Kindle Keys" app is built. Safe to run again after a change.
# run:     only the helper, in this terminal.
NAME=io.github.adarsh-polsey.kindle-desk
HERE="$(cd "$(dirname "$0")" && pwd)"
PLIST="$HOME/Library/LaunchAgents/$NAME.plist"
LOG="$HOME/Library/Logs/kindle-helper.log"
CONFIG="$HOME/.config/kindle-desk"
KEY="$CONFIG/key"
APP="$HOME/Applications/Kindle Keys.app"
NODE="$(command -v node)"
ME="gui/$(id -u)"
[ -x "$NODE" ] || { echo "Node not found"; exit 1; }

# What is yours stays out of this folder: the settings, the todo, and the secret both sides need.
# The Kindle's copy of the secret is /mnt/us/desk/key.
mkdir -p "$CONFIG"
[ -f "$CONFIG/settings.json" ] || cp "$HERE/settings.example.json" "$CONFIG/settings.json"
if [ ! -f "$KEY" ]; then
    (umask 077 && openssl rand -hex 32 >"$KEY")
    echo "made a new key in $KEY: tools/kindle install puts it on the Kindle"
fi

bar_folder() { defaults read com.ameba.SwiftBar PluginDirectory 2>/dev/null; }

install_helper() {
    # Again after an update that changed what it needs.
    [ "$HERE/node_modules/.package-lock.json" -nt "$HERE/package-lock.json" ] || (cd "$HERE" && npm ci --ignore-scripts --no-audit --no-fund) || exit 1
    mkdir -p "$(dirname "$PLIST")" "$(dirname "$LOG")"
    # AbandonProcessGroup: a Claude session it started stays when the helper restarts.
    cat >"$PLIST" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$NODE</string><string>$HERE/helper.mjs</string></array>
<key>RunAtLoad</key><true/>
<key>KeepAlive</key><true/>
<key>AbandonProcessGroup</key><true/>
<key>StandardOutPath</key><string>$LOG</string>
<key>StandardErrorPath</key><string>$LOG</string>
</dict></plist>
P
    plutil -lint -s "$PLIST" || exit 1
    launchctl bootout "$ME/$NAME" 2>/dev/null && sleep 1
    launchctl bootstrap "$ME" "$PLIST" && echo "helper: runs now, and at every login"
}

install_keys() {
    mkdir -p "$APP/Contents/MacOS"
    swiftc -O -o "$APP/Contents/MacOS/keys" "$HERE/bar/keys.swift" || exit 1
    cat >"$APP/Contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>$NAME.keys</string>
<key>CFBundleName</key><string>Kindle Keys</string>
<key>CFBundleExecutable</key><string>keys</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>LSUIElement</key><true/>
<key>LSMultipleInstancesProhibited</key><false/>
<key>NSAppTransportSecurity</key><dict><key>NSAllowsLocalNetworking</key><true/></dict>
</dict></plist>
P
    codesign --force --sign - "$APP" 2>/dev/null && echo "typing window: $APP"
}

install_bar() {
    bar="$(bar_folder)"
    [ -d "$bar" ] || { echo "SwiftBar is not set up, so there is no menu"; return; }
    ln -sf "$HERE/bar/kindle.1m.sh" "$bar/kindle.1m.sh" && echo "menu: $bar/kindle.1m.sh"
    pgrep -xq SwiftBar && open -g "swiftbar://refreshallplugins"
}

case "$1" in
run) exec "$NODE" "$HERE/helper.mjs" ;;
install) install_helper; install_keys; install_bar ;;
restart) launchctl kickstart -k "$ME/$NAME" ;;
remove)
    launchctl bootout "$ME/$NAME" 2>/dev/null
    rm -f "$PLIST" "$(bar_folder)/kindle.1m.sh"
    rm -rf "$APP"
    echo "removed; your todo, settings and key stay in $CONFIG"
    ;;
status)
    launchctl print "$ME/$NAME" 2>/dev/null | grep -E '^[[:space:]]*(state|pid) =' || echo "not installed"
    [ -f "$LOG" ] && tail -n 10 "$LOG"
    ;;
*) echo "usage: $0 install|remove|restart|status|run"; exit 1 ;;
esac
