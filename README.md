# kindle-desk

[![test](https://github.com/Adarsh-Polsey/kindle-desk/actions/workflows/test.yml/badge.svg)](https://github.com/Adarsh-Polsey/kindle-desk/actions/workflows/test.yml)

An old Kindle 4 as a quiet companion for your desk: a big clock, your todo, a focus timer, books, two small
games, and what your [Claude Code](https://claude.com/claude-code) sessions are doing. A small helper on your
Mac brings what the Kindle cannot fetch itself. No cloud, no account, no telemetry.

![Nine screens: Home, the Dock, Todo, Read, the menu in a book, Focus, Claude, Blocks and Dino](docs/images/screens.png)

## What it does

- **Dock.** Left alone for five minutes, it becomes a clock with your current task.
- **Todo and reminders.** One list on both devices. "Tea in 10m" becomes a reminder and wakes the Kindle.
- **Focus.** A pomodoro timer that stays at the edge of every screen, books included.
- **Read.** EPUB, AZW3 and PDF through [KOReader](https://github.com/koreader/koreader), behind one short menu.
  Send a web page or a Markdown file from the Mac and it arrives as a small book.
- **Claude.** Which sessions work and which wait for you, a live look inside one, and a start in a folder you listed.
- **Games.** Dino and Blocks, in sessions of 15 minutes.

Everything but Claude and sending works without the Mac. It all turns to any of the four sides.

## What you need

- A **Kindle 4** (the one without touch), firmware **4.1.4**, jailbroken, with USBNetwork. No other model was tried.
- A **Mac** with [Node.js](https://nodejs.org) 22 or newer and [Zig](https://ziglang.org/download/) 0.17.
- For the menu bar: [SwiftBar](https://github.com/swiftbar/SwiftBar) and `jq`. For typing on the Kindle from it, and to
  open the app: Xcode's command line tools.
- For the Claude page: Claude Code and `tmux`. Without them, the rest still works. If yours are not in the usual
  place, [say where](docs/how-it-works.md#on-the-mac).

> [!WARNING]
> Jailbreaking can break a Kindle, and this changes its firewall and stops its own reader while it runs. The last
> row of its Settings brings the reader back. Use a Kindle you can afford to lose.

## Start

```sh
git clone https://github.com/Adarsh-Polsey/kindle-desk.git && cd kindle-desk
mac/helper.sh install      # Kindle Desk in Applications, its helper at every login, the menu
./build.sh                 # the program for the Kindle
tools/kindle install       # over the USB cable
```

The Kindle has to be prepared once before the last line works: [docs/setup.md](docs/setup.md) has every step. Then open
**Kindle Desk**, or http://localhost:9103: the console on your Mac. Nothing runs from this folder, so it can go anywhere.

## Documents

- [Setting it up](docs/setup.md): the jailbreak, the cable, the firewall, KOReader, taking it off again
- [Using it](docs/using.md): what each button does, reminders, the console and the menu bar
- [How it works](docs/how-it-works.md): the parts, the encrypted line, sleep, and what the Kindle may ask for
- [Contributing](CONTRIBUTING.md), [security](SECURITY.md) and [what changed](CHANGELOG.md)

## License

[MIT](LICENSE), except `kindle/koreader/`, which runs inside KOReader and has its license, the
[AGPL 3.0](kindle/koreader/LICENSE) or later. The first half of `kindle/firewall/iptables` is the Kindle's own file.
Included work of others:
[stb_truetype](https://github.com/nothings/stb) (MIT or public domain), [Monocypher](https://monocypher.org) 4.0.3
(BSD or CC0), Plus Jakarta Sans and JetBrains Mono, with fewer characters (OFL, in `fonts/`).

Not connected to Amazon, Anthropic or KOReader. Kindle is a trademark of Amazon.
