# How it works

```
 Kindle                                       Mac
 ┌──────────────────────────────┐             ┌──────────────────────────────┐
 │ desk (C, one static program) │  port 9101  │ helper.mjs (Node)            │
 │   screen, buttons, todo copy │◄────────────┤   the todo, Claude's list    │
 │   KOReader, only for pages   │  encrypted  │   the console, port 9103     │
 └──────────────────────────────┘             └──────────────────────────────┘
```

The Mac dials the Kindle, over the cable or Wi-Fi. While the Kindle is alone it says "here I am" on UDP 9102 every 5
seconds, which finds it at a new address. The Mac also remembers the last one, because not every Wi-Fi passes that on.

## What the two may say to each other

- **The line is encrypted and authenticated**, with a 32-byte key that both sides hold. `src/link.h` has the rules.
  The Mac itself is open to the network only on UDP 9102, and all it does there is hear "here I am" and dial back.
- **The Kindle can only ask.** To start Claude in a folder of the settings, by its number. To look into one session. To
  add, tick, move or delete a task. To say when a reminder is set or rings. It cannot send a command, type to
  Claude, or approve anything.
- A start runs `claude --remote-control` in the tmux session `kindle-<folder>`. Take it over on your phone, or with
  `tmux attach -t kindle-<folder>`.
- The console listens on 127.0.0.1 only. It checks the `Host` and `Origin` of a request, so another website in your
  browser cannot use it. It loads nothing from the internet.
- A web page that you send is fetched by the Mac. Its pictures and redirects may not lead into your own network, unless
  you typed a local address yourself: a number, `localhost`, or a name that ends in `.local` or has no dot.

When both change the same task while they are apart, the Kindle's change wins.

## On the Kindle

| File | Does |
| --- | --- |
| `main.c` | the loop: waits for buttons, the line and the clock; sleep |
| `ui.c` | the screens, and which button does what |
| `dash.c`, `view.c`, `todo.c`, `task.c` | the lists, a look into a session, the todo and a task's menu |
| `dock.c`, `focus.c`, `remind.c`, `games.c` | the Dock, the timer, reminders, the games |
| `settings.c`, `wifi.c`, `board.c`, `config.c` | Settings, joining a network, the keyboard on the screen, what was chosen |
| `draw.c`, `icons.c`, `fb.c` | drawing, and the e-ink screen, which refreshes only what changed |
| `keys.c`, `power.c`, `keep.c` | the buttons, the battery, saving a file so that an empty battery cannot harm it |
| `reader.c`, `files.c` | starts KOReader, keeps the books folder |
| `link.c`, `mac.c` | the encrypted line, and what is said on it |

It lives in `/mnt/us/desk/`: the program, `desk.sh` and two more scripts, `settings`, `key`, and what it remembers
(`todo`, `reminders`, `focus`, `scores`, `look`, and `wifi-off` while the Wi-Fi is switched off). `desk.sh start` copies
the program to memory, stops Amazon's reader and starts ours, again when it crashes.

`tools/kindle boot` adds `/etc/rc5.d/S99desk`. It waits until Amazon's reader is completely up, because the Kindle
counts starts that did not finish and shows a repair screen after a few. While the Kindle is a USB drive it waits for
its files, up to a quarter of an hour. Then `desk.sh boot` leaves a file `boot-failed`, starts the program, and removes
the file once it has run for half a minute. So a start that fails is not tried again until one by hand works.

**Wi-Fi.** The Kindle's own Wi-Fi program drops a network that cannot reach Amazon. `desk.sh` starts it with `-n`,
which ends that check. It does not use `-p`, which would keep the radio fully awake and cost battery. `wifi.sh` never switches it on while the firewall has no
line that keeps Amazon away. The clock and the time zone come from the Mac, because the firewall also blocks internet time.

**Sleep** is the real one, with the Wi-Fi off. The clock chip wakes the Kindle for a reminder. There is always an
alarm in it, a month ahead when nothing else is due: when one is only taken away, the kernel puts a switched-off alarm
5 minutes ahead, and this chip rings all the same. The Kindle waits 2.5 seconds first, because a screen that falls
asleep in the middle of a flash stays dark. The line to the Mac ends before the sleep, so that a time the Mac sent
just before is not read hours later. The power switch is not a button: the kernel announces it as a `yoshibutton`
event.

**Amazon's `phd`** looks for its server every 2 seconds and never gets through our firewall. `desk.sh` stops it, and starts
it again with Amazon's reader.

## KOReader, unseen

KOReader draws the pages and does nothing else. `kindle/koreader/2-desk.lua` is a user patch that KOReader loads by
itself. It gives the buttons their meaning, brings our menu, and keeps away KOReader's own menus, add-ons, file
manager, messages and Wi-Fi switch. KOReader itself is not changed.

`read.sh` starts it directly and not through `koreader.sh`, so a book opens in about four seconds. How far you are
comes from the notes KOReader keeps beside each book. Close a book with a button and not with a signal, which loses
the page.

The tests do not run KOReader, so changes to the patch are tried on the Kindle.

## On the Mac

`helper.sh install` copies these into `/Applications/Kindle Desk.app`, and everything runs from there: the helper through
a LaunchAgent, the menu through a link in SwiftBar's folder. An account that may not write there gets it in its own
`~/Applications`.

| File | Does |
| --- | --- |
| `helper.mjs` | the line to the Kindle, Claude's sessions, starting one |
| `todo.mjs` | the todo, one JSON file |
| `site.mjs`, `console.*`, `todo.*`, `app.css` | the console and the todo's page |
| `reads.mjs` | turns a web page or Markdown into a small EPUB, in a thread of its own with a time limit |
| `bar/kindle.1m.sh` | the menu bar item |
| `app/app.swift` | the app: opens the console, or for the menu the window that passes on what you type |

What is yours is in `~/.config/kindle-desk/`: `settings.json`, `todo.json`, `key`, and the Kindle's last address.
`settings.json` can have:

| Name | Is | Without it |
| --- | --- | --- |
| `start` | the folders in which the Kindle may start Claude | none |
| `kindle` | addresses to try, beside the last one and "here I am" | `192.168.15.244`, the cable |
| `claude`, `tmux` | where these programs are | `~/.local/bin/claude`, `/opt/homebrew/bin/tmux` |
| `shell` | the shell that starts Claude | `/bin/zsh` |
| `port`, `announcePort`, `consolePort` | the three ports | 9101, 9102, 9103 |
