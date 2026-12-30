#!/bin/sh
# KUAL's button. KUAL runs inside Amazon's reader, which stops while this starts, so it goes on by itself.
trap "" HUP
[ "$(nice)" = 5 ] && renice -n -5 $$ >/dev/null 2>&1 # what KUAL starts is slowed down
(sleep 1; sh /mnt/us/desk/desk.sh start) >/tmp/desk-kual.log 2>&1 </dev/null &
