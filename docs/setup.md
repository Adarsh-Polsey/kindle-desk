# Setting it up

About an hour, most of it the jailbreak. Everything here was done on a Kindle 4 with firmware 4.1.4.

## 1. Jailbreak

Follow [MobileRead's page for the Kindle 4](https://wiki.mobileread.com/wiki/Kindle4NTHacking). You need the
jailbreak itself, the developer keys (MKK), KUAL, and USBNetwork. None of them is part of this project.

Keep the Kindle's Wi-Fi off until step 4 is done, so Amazon cannot send an update that removes the jailbreak.

## 2. The cable

1. With the Kindle unplugged: KUAL → USBNetwork → Toggle USBNetwork. Then plug it in.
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

## 3. The Mac

```sh
mac/helper.sh install
```

It makes a secret key, starts the helper now and at every login, and puts an item into SwiftBar if you have it.
Then list the folders the Kindle may start Claude in, up to 32, and restart the helper:

```sh
open -t ~/.config/kindle-desk/settings.json
mac/helper.sh restart
```

## 4. The firewall

**Do not skip this.** It is what keeps Amazon from updating the Kindle. Over Wi-Fi the Kindle can then talk only to
its own network, and only port 9101, for the Mac helper, is open there. The program refuses to switch the Wi-Fi
on without it.

First keep the original, then put ours in its place. The Kindle loads it at every start:

```sh
tools/kindle ssh 'mkdir -p /mnt/us/desk && cp /etc/sysconfig/iptables /mnt/us/desk/iptables.orig'
tools/kindle ssh 'mntroot rw && cat >/etc/sysconfig/iptables && mntroot ro' <kindle/firewall/iptables
tools/kindle ssh 'reboot'
```

After the restart, connect the cable again. This must show a `DROP` line for `wlan0`:

```sh
tools/kindle ssh 'iptables -L OUTPUT -n -v'
```

## 5. KOReader, for books

Unpack the plain `kindle` build of a [KOReader release](https://github.com/koreader/koreader/releases) into
`/mnt/us`, so that `/mnt/us/koreader/reader.lua` exists. v2026.07.1 is the one that was tried. Leave this out if
you do not want books.

## 6. The program

```sh
./build.sh
tools/kindle install
```

Home appears after a few seconds. Join your Wi-Fi in its Settings (Menu on Home), then you can unplug it: the Mac
finds it again by itself.

To be greeted by name, set `DESK_NAME` in `/mnt/us/desk/settings` on the Kindle.

After a restart, the Kindle shows its own reader. Start this again with:

```sh
tools/kindle ssh '/mnt/us/desk/desk.sh start'
```

## Taking it off again

```sh
tools/kindle ssh '/mnt/us/desk/desk.sh stop'     # the Kindle's own reader comes back
mac/helper.sh remove                             # keeps your todo, settings and key
```

To remove everything, also put `iptables.orig` back the same way as in step 4, and delete `/mnt/us/desk`. Amazon
can then update the Kindle again.

## When something is wrong

- `tools/kindle ssh '/mnt/us/desk/desk.sh status'` shows whether it runs, its Wi-Fi, and its last lines.
- `mac/helper.sh status` shows the same for the helper.
- A book that does not open: KOReader's own log is `/mnt/us/koreader/crash.log`.
- A small crossed out laptop beside the date means that the Kindle does not hear the Mac. Some office and guest
  networks keep devices apart. The cable always works.
