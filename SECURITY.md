# Security

Please report a problem in private: on GitHub, **Security → Report a vulnerability**. Do not open a public issue for
it. This is a spare-time project, so an answer can take a week. Only the newest version on `main` gets fixes.

## What it promises

- Nobody else on the network can read, change or replay what the Mac and the Kindle say to each other.
- The Kindle cannot run a command on the Mac. It can only start Claude in a folder that you listed.
- Another website open in your browser cannot use the console on `localhost`.
- A web page or file that you send to the Kindle cannot run code on the Mac, and a page from the internet cannot
  make the Mac open an address in your own network. Only a page that you name by its local address can.

A way around one of these is what I want to hear about.

## What it does not promise

- **The cable.** USBNetwork gives `root` without a password to whoever holds the Kindle or its cable, and
  `tools/kindle` trusts the Kindle's old SSH server.
- **The Kindle itself.** Its system is old and gets no fixes. The key lies on it unprotected. If you lose
  it, delete `~/.config/kindle-desk/key` and run `mac/helper.sh install` again. Who has the key can also read
  what they recorded of the line before.
- **Other programs on your Mac.** Whatever runs there as you can use the console and read your todo.
