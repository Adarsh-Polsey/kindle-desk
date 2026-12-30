#!/bin/sh
# The Mac side: helper.sh install | remove | restart | status | run
# install: puts "Kindle Desk" into Applications, runs its helper now and at every login, and puts the Kindle menu
#          into SwiftBar. The app has a copy of everything, so run this again after a change here.
# run:     only the helper, from this folder, in this terminal.
NAME=io.github.adarsh-polsey.kindle-desk
HERE="$(cd "$(dirname "$0")" && pwd)"
PLIST="$HOME/Library/LaunchAgents/$NAME.plist"
LOG="$HOME/Library/Logs/kindle-helper.log"
CONFIG="$HOME/.config/kindle-desk"
KEY="$CONFIG/key"
[ -w /Applications ] && APPS=/Applications || APPS="$HOME/Applications" # not every account may write there
APP="$APPS/Kindle Desk.app"
NODE="$(command -v node)"
ME="gui/$(id -u)"
[ -x "$NODE" ] || { echo "Node not found"; exit 1; }

# What the app needs from here. The tests run a helper from such a copy, too.
pack() {
    # Again after an update that changed what it needs.
    [ "$HERE/node_modules/.package-lock.json" -nt "$HERE/package-lock.json" ] || (cd "$HERE" && npm ci --ignore-scripts --no-audit --no-fund) || exit 1
    mkdir -p "$1" && cp -R "$HERE"/*.mjs "$HERE"/*.html "$HERE"/*.js "$HERE"/*.css "$HERE/package.json" "$HERE/node_modules" "$HERE/bar/kindle.1m.sh" "$1/" || exit 1
}
[ "$1" = pack ] && { pack "$2"; exit; }

# What is yours stays out of this folder: the settings, the todo, and the secret both sides need.
# The Kindle's copy of the secret is /mnt/us/desk/key.
mkdir -p "$CONFIG"
[ -f "$CONFIG/settings.json" ] || cp "$HERE/settings.example.json" "$CONFIG/settings.json"
if [ ! -f "$KEY" ]; then
    (umask 077 && openssl rand -hex 32 >"$KEY")
    echo "made a new key in $KEY: tools/kindle install puts it on the Kindle"
fi

bar_folder() { defaults read com.ameba.SwiftBar PluginDirectory 2>/dev/null; }

icon() { # from, to
    set="$(mktemp -d)/icon.iconset"
    mkdir "$set"
    for size in 16 32 128 256 512; do
        sips -z $size $size "$1" --out "$set/icon_${size}x$size.png" >/dev/null
        sips -z $((size * 2)) $((size * 2)) "$1" --out "$set/icon_${size}x$size@2x.png" >/dev/null
    done
    iconutil -c icns -o "$2" "$set"
    rm -r "$(dirname "$set")"
}

install_app() {
    work="$(mktemp -d)" new="$work/Kindle Desk.app/Contents"
    pack "$new/Resources"
    mkdir "$new/MacOS"
    icon "$HERE/app/icon.png" "$new/Resources/icon.icns"
    cat >"$new/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>$NAME.app</string>
<key>CFBundleName</key><string>Kindle Desk</string>
<key>CFBundleExecutable</key><string>app</string>
<key>CFBundleIconFile</key><string>icon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$("$NODE" -p 'require(process.argv[1]).version' "$HERE/package.json")</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>LSUIElement</key><true/>
<key>NSAppTransportSecurity</key><dict><key>NSAllowsLocalNetworking</key><true/></dict>
</dict></plist>
P
    # Without Xcode's tools the helper and the menu still work, but the app does not open and there is no typing window.
    if xcrun -f swiftc >/dev/null 2>&1; then
        xcrun swiftc -O -o "$new/MacOS/app" "$HERE/app/app.swift" && codesign --force --sign - "$work/Kindle Desk.app" 2>/dev/null || exit 1
    else
        echo "no swiftc: typing on the Kindle needs Xcode's command line tools"
    fi
    launchctl bootout "$ME/$NAME" 2>/dev/null && sleep 1
    rm -rf "$APP"
    mkdir -p "$APPS" && mv "$work/Kindle Desk.app" "$APP" && rmdir "$work" || exit 1
    echo "app: $APP"
}

install_helper() {
    mkdir -p "$(dirname "$PLIST")" "$(dirname "$LOG")"
    # AbandonProcessGroup: a Claude session it started stays when the helper restarts.
    cat >"$PLIST" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$NODE</string><string>$APP/Contents/Resources/helper.mjs</string></array>
<key>RunAtLoad</key><true/>
<key>KeepAlive</key><true/>
<key>AbandonProcessGroup</key><true/>
<key>StandardOutPath</key><string>$LOG</string>
<key>StandardErrorPath</key><string>$LOG</string>
</dict></plist>
P
    plutil -lint -s "$PLIST" || exit 1
    launchctl bootstrap "$ME" "$PLIST" && echo "helper: runs now, and at every login"
}

install_bar() {
    bar="$(bar_folder)"
    [ -d "$bar" ] || { echo "SwiftBar is not set up, so there is no menu"; return; }
    ln -sf "$APP/Contents/Resources/kindle.1m.sh" "$bar/kindle.1m.sh" && echo "menu: $bar/kindle.1m.sh"
    pgrep -xq SwiftBar && open -g "swiftbar://refreshallplugins"
}

case "$1" in
run) exec "$NODE" "$HERE/helper.mjs" ;;
install) install_app; install_helper; install_bar ;;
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
