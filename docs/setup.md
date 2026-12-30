# Setting it up

About an hour, most of it the jailbreak. Everything here was done on a Kindle 4 with firmware 4.1.4.

## 1. Jailbreak

Read [MobileRead's page for the Kindle 4](https://wiki.mobileread.com/wiki/Kindle4NTHacking) first: it has the jailbreak,
and how to make a backup, which you should. Then install, in this order:

1. the jailbreak
2. the developer keys and [KUAL](https://www.mobileread.com/forums/showthread.php?t=203326), a small menu that starts
   the other things
3. [USBNetwork](https://www.mobileread.com/forums/showthread.php?t=88004), which makes the cable a network

None of them is part of this project. **Keep the Kindle's Wi-Fi off until step 5 is done**, so Amazon cannot send an
update that removes the jailbreak.

## 2. KOReader, for books

While the Kindle is still a USB drive, unpack the plain `kindle` build of a
[KOReader release](https://github.com/koreader/koreader/releases) onto it, so that it has a folder `koreader` with
`reader.lua` in it. v2026.07.1 is the one that was tried. Leave this out if you do not want books.

If you use KOReader already: while this is installed, KOReader has our short menu instead of its own, and your look for
books changes. "Taking it off again" has how to undo that.

## 3. The cable

1. With the Kindle unplugged: KUAL → USBNetwork → Toggle USBNetwork. Then plug it in. It is no drive now, until you
   toggle it again.
2. On the Mac, find its port. It is the "RNDIS/Ethernet Gadget":

   ```sh
   networksetup -listallhardwareports
   ```

3. In System Settings → Network → RNDIS/Ethernet Gadget → TCP/IP, set the address by hand: `192.168.15.201`,
   subnet mask `255.255.255.0`, router empty.
4. Try it. This opens a shell on the Kindle, whose `root` has no password:

   ```sh
   tools/kindle ssh
   ```

After a restart of the Kindle, USBNetwork is off. Do the first line again before you use the cable.

## 4. The Mac

```sh
mac/helper.sh install
```

It makes a secret key, puts **Kindle Desk** into Applications, starts its helper now and at every login, and puts an
item into SwiftBar if you have it. The app is a copy, so do this again after an update or a change.

Then list the folders the Kindle may start Claude in, and restart the helper:

```sh
open -t ~/.config/kindle-desk/settings.json
mac/helper.sh restart
```

macOS may ask whether `node` may find devices on your local network. The helper needs that.

## 5. The firewall

**Do not skip this.** It is what keeps Amazon from updating the Kindle. Over Wi-Fi the Kindle can then talk only to
its own network, and only port 9101, for the Mac helper, is open there. The program does not switch the Wi-Fi on
without it.

```sh
tools/kindle firewall
tools/kindle ssh reboot
```

The first line keeps the Kindle's own file as `/mnt/us/desk/iptables.orig`, and changes nothing unless the new one has
arrived whole. After the restart, toggle USBNetwork again. This must show a `DROP` line for `wlan0`:

```sh
tools/kindle ssh 'iptables -L OUTPUT -n -v'
```

## 6. The program

```sh
./build.sh
tools/kindle install
```

Home appears after a few seconds. Join your Wi-Fi in its Settings (Menu on Home), then you can unplug it: the Mac
finds it again by itself. If the password does not work there, join once with the Kindle's own reader.

To be greeted by name, set `DESK_NAME` in `/mnt/us/desk/settings` on the Kindle, then
`tools/kindle ssh '/mnt/us/desk/desk.sh restart'`.

After a restart, the Kindle shows its own reader. **KUAL → Start desk** brings this back. The other way round, it is
the last row of Settings.

## 7. Open it by itself, if you like

```sh
tools/kindle boot
```

From then on, the Kindle's own reader comes first when it starts, and this about ten seconds later. When it was
plugged into a computer, eject it there first. If it fails once, it stays with the reader until **Start desk** works.

`tools/kindle boot off` ends it. Without a network over the cable, a file `no-boot` in the folder `desk` on the Kindle's
drive does the same. While this runs, plugging the Kindle in only charges it. To see its drive, restart it with the
cable in, or go to its own reader first.

## Taking it off again

```sh
tools/kindle ssh '/mnt/us/desk/desk.sh stop'     # the Kindle's own reader comes back
mac/helper.sh remove                             # keeps your todo, settings and key
```

To remove everything, do this as well. From the restart on, Amazon can update the Kindle again:

```sh
tools/kindle boot off
tools/kindle ssh 'rm -r /mnt/us/extensions/desk'              # the button in KUAL
tools/kindle ssh 'rm /mnt/us/koreader/patches/2-desk.lua'     # KOReader has its own menus again
tools/kindle firewall off && tools/kindle ssh 'rm -r /mnt/us/desk; reboot'
```

## When something is wrong

- `tools/kindle ssh '/mnt/us/desk/desk.sh status'` shows whether it runs, its Wi-Fi, and its last lines.
- `mac/helper.sh status` shows the same for the helper. `EHOSTUNREACH` there, with the Kindle on, means that macOS does
  not let it: System Settings → Privacy & Security → Local Network → `node`.
- A book that does not open: KOReader's own log is `/mnt/us/koreader/crash.log`.
- A small crossed out laptop beside the date means that the Kindle does not hear the Mac. Some office and guest
  networks keep devices apart. The cable always works.
