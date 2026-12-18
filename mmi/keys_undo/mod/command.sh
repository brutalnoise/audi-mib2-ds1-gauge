#!/bin/ksh
# ds1gauge KEYS add-on: UNDO  (green menu -> Run individual script)
# Puts Audi's original lsd.sh back (verified byte for byte) and removes the add-on files.
export PATH=/proc/boot:/bin:/sbin:/usr/bin:/usr/sbin:/armle/bin:/armle/sbin:/armle/usr/bin:/armle/usr/sbin:$PATH
export LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target:/armle/lib/dll:/lib:/armle/usr/lib
SD=/net/mmx/fs/sda0
[ -f /fs/sda0/mod/command.sh ] && SD=/fs/sda0
mount -uw "$SD" 2>/dev/null
P=$SD/mod/ds1keys
LOG=$P/keys_log.txt
say() { echo "$*" >> $LOG; }
fail() { say "ABORTED: $*"; mount -ur /net/mmx/mnt/app 2>/dev/null; rm -f /tmp/ds1k_tool; sync; exit 1; }
say ""
say "=== keys UNDO ==="
ORIG="4125 81061653"; NEW="4383 79f99239"
LS=/net/mmx/mnt/app/eso/hmi/lsd/lsd.sh
H=/net/mmx/mnt/app/ds1gauge/hmi
[ -f $P/ds1gauge ] || fail "missing $P/ds1gauge on the card"
cp $P/ds1gauge /tmp/ds1k_tool && chmod 755 /tmp/ds1k_tool || fail "cannot copy tool"
T=/tmp/ds1k_tool
CUR=$($T -h $LS)
say "lsd.sh: $CUR"
mount -uw /net/mmx/mnt/app || fail "cannot make /mnt/app writable"
if [ "$CUR" = "$ORIG" ]; then
  say "lsd.sh is already the original"
else
  if [ "$CUR" = "$NEW" ]; then
    $T -k $LS $LS.ds1new >> $LOG 2>&1 || { rm -f $LS.ds1new; fail "cannot remove the line"; }
  elif [ -f $LS.ds1orig ] && [ "$($T -h $LS.ds1orig)" = "$ORIG" ]; then
    say "lsd.sh is an earlier test version - using the saved original"
    cp $LS.ds1orig $LS.ds1new || fail "cannot copy the backup"
  else
    fail "lsd.sh is not a known version and there is no valid backup - not touching it"
  fi
  [ "$($T -h $LS.ds1new)" = "$ORIG" ] || { rm -f $LS.ds1new; fail "result is not the original"; }
  chmod 755 $LS.ds1new
  mv -f $LS.ds1new $LS
  sync
  [ "$($T -h $LS)" = "$ORIG" ] || fail "!!! NOT verified - put an empty file ds1gauge_restore_lsd on the card and restart !!!"
  say "original lsd.sh is back"
fi
rm -rf $H
sync
mount -ur /net/mmx/mnt/app 2>/dev/null
rm -f $T
say "KEYS UNDO OK - restart the MMI"
sync
