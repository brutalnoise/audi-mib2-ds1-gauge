#!/bin/ksh
# ds1gauge UNINSTALL  (green menu -> Run individual script)
# Stops the service, removes the ds1gauge line from boot.sh (verified), deletes
# /mnt/app/ds1gauge and copies the logs/results to the card.
export PATH=/proc/boot:/bin:/sbin:/usr/bin:/usr/sbin:/armle/bin:/armle/sbin:/armle/usr/bin:/armle/usr/sbin:$PATH
export LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target:/armle/lib/dll:/lib:/armle/usr/lib
SD=/net/mmx/fs/sda0
[ -f /fs/sda0/mod/command.sh ] && SD=/fs/sda0
mount -uw "$SD" 2>/dev/null
P=$SD/mod/ds1gauge_install
LOG=$P/uninstall_log.txt
say() { echo "$*" >> $LOG; }
fail() { say "ABORTED: $*"; mount -ur /net/mmx/mnt/app 2>/dev/null; mount -ur /net/mmx/mnt/system 2>/dev/null; rm -f /tmp/ds1g_tool; sync; exit 1; }
say ""
say "=== ds1gauge uninstall $(date 2>/dev/null) ==="
APP=/net/mmx/mnt/app/ds1gauge
BOOT=/net/mmx/mnt/system/etc/boot/boot.sh
[ -f $P/ds1gauge ] || fail "missing $P/ds1gauge on the card"
cp $P/ds1gauge /tmp/ds1g_tool && chmod 755 /tmp/ds1g_tool || fail "cannot copy program to /tmp"
T=/tmp/ds1g_tool
# the keys add-on line in Audi's lsd.sh (if enabled) goes too: it points into $APP
LS=/net/mmx/mnt/app/eso/hmi/lsd/lsd.sh; LS_ORIG="4125 81061653"
KEYS=0
if grep ds1gauge $LS > /dev/null 2>&1; then
  [ -f $LS.ds1orig ] && [ "$($T -h $LS.ds1orig)" = "$LS_ORIG" ] || fail "lsd.sh has the keys add-on line but no valid backup - run ds1keys_undo first, or ask for help"
  KEYS=1
fi

# 1. stop the service (it hides the gauges first)
touch /tmp/ds1gauge.stop; sleep 3

# 1b. keys add-on: original lsd.sh back (while the boot line and its recovery switch still exist)
if [ $KEYS = 1 ]; then
  mount -uw /net/mmx/mnt/app || fail "cannot make /mnt/app writable"
  cp $LS.ds1orig $LS.ds1new && chmod 755 $LS.ds1new && mv -f $LS.ds1new $LS; sync
  [ "$($T -h $LS)" = "$LS_ORIG" ] || fail "!!! lsd.sh NOT verified - put an empty file ds1gauge_restore_lsd on the card and restart !!!"
  say "lsd.sh: keys add-on line removed, original verified"
  mount -ur /net/mmx/mnt/app 2>/dev/null
fi

# 2. remove the boot line
if grep ds1gauge $BOOT > /dev/null; then
  mount -uw /net/mmx/mnt/system || fail "cannot make /mnt/system writable"
  $T -r $BOOT $BOOT.ds1new >> $LOG 2>&1 || { rm -f $BOOT.ds1new; fail "boot.sh has ds1gauge text this script does not recognise - not touching it"; }
  sh -n $BOOT.ds1new || { rm -f $BOOT.ds1new; fail "syntax check failed"; }
  if [ -f $BOOT.ds1orig ]; then $T -c $BOOT.ds1new $BOOT.ds1orig >> $LOG 2>&1 || say "note: result differs from the backup made at install"; fi
  chmod 755 $BOOT.ds1new
  mv -f $BOOT.ds1new $BOOT
  sync
  grep ds1gauge $BOOT > /dev/null && fail "!!! ds1gauge line still in boot.sh - do not reboot, ask for help with uninstall_log.txt !!!"
  say "boot.sh: ds1gauge line removed and verified ($($T -h $BOOT))"
  rm -f $BOOT.ds1orig
  mount -ur /net/mmx/mnt/system 2>/dev/null
else
  say "boot.sh has no ds1gauge line"
fi

# 3. logs and results to the card, then remove the files
mkdir -p $P/logs
cp /mnt/ota/ds1gauge/* $P/logs/ 2>/dev/null
rm -rf /mnt/ota/ds1gauge
mount -uw /net/mmx/mnt/app || fail "cannot make /mnt/app writable"
rm -rf $APP
sync
mount -ur /net/mmx/mnt/app 2>/dev/null
rm -f /tmp/ds1gauge.stop /tmp/ds1g_tool
say "UNINSTALL OK - logs and results are in mod/ds1gauge_install/logs"
sync
