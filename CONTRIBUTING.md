# Contributing

Thank you for looking at this. It is a small project for one kind of Kindle, so please open an issue before a large
change.

## Build and test

You need [Zig](https://ziglang.org/download/) 0.17, Node.js 22 or newer, and Python 3. No Kindle is needed for the
tests: they run the same program on your computer, with a file as its screen.

```sh
(cd mac && npm ci --ignore-scripts)    # once
test/all.sh                            # every test, about a minute
./build.sh                             # the program for the Kindle
```

`build.sh` looks for Zig in your `PATH` and in `~/.local/opt/zig-*/`. Set `ZIG=/path/to/zig` for another place.

`test/all.sh` prints the folder with a picture of every screen. Look at them when you change how something is drawn.

## On the Mac

`mac/helper.sh install` puts your changes into the app and starts it again. To see what the helper says, stop that one with
`mac/helper.sh remove` and use `mac/helper.sh run`, which runs it from this folder.

## On a Kindle

```sh
tools/kindle install          # puts the new build there and restarts it
tools/kindle press down enter # presses buttons
tools/kindle shot build/a.png # saves what is on the screen
```

`kindle/koreader/2-desk.lua` can only be tried there.

## Branches and changes

- `dev` is where work happens; open pull requests against it. `main` is what runs on a real Kindle.
- One commit for one thing, with a subject that says what changes for whoever uses it.
- A change in behaviour comes with a test. The tests are plain programs without a framework.
- Match the code around yours: four spaces, no new libraries without a good reason, comments that say why.

## Never

- **Do not loosen `kindle/firewall/iptables`** without saying so loudly. It protects the jailbreak.
- Do not give the Kindle a way to run a command on the Mac, to type to Claude, or to approve something.
- Do not commit anything from `~/.config/kindle-desk/`.
