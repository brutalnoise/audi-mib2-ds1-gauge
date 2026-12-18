#!/bin/ksh
# ds1gauge KEYS add-on: ENABLE  (green menu -> Run individual script)
#
# Lets the gauge use the steering-wheel star button and the MMI knob, and keeps those keys
# away from the hidden menu while the gauge is on screen. It installs our small add-on for
# Audi's menu software (ds1keys.jar) and adds ONE line to the menu software's start script
# (/eso/hmi/lsd/lsd.sh). That line points the menu software to copies of its own two start
# lists with the add-on added (in /mnt/app/ds1gauge/hmi/); Audi's own files are not changed.
#
# Safety: every file is checked against the known firmware version (size + CRC) before and
# after, lsd.sh is backed up (lsd.sh.ds1orig on the MMI and on the card), and the gauge
# service must have the SD-card recovery switch (ds1gauge_restore_lsd) installed first.
# Undo: ds1keys_undo.zip.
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
say "=== keys ENABLE (ds1keys add-on) ==="
# known firmware MHI2_ER_AU57x_K3663: "<size> <crc32>"
ORIG="4125 81061653"; NEW="4383 79f99239"; OLD1="4273 9d9dac52"; OLD2="4319 c28f46fc"
LM_ORIG="6767 19d076c7"; LM_NEW="6707 e0b154db"
BU_ORIG="7067 c5d22043"; BU_NEW="7100 59797271"
LSD=/net/mmx/mnt/app/eso/hmi/lsd
LS=$LSD/lsd.sh
APP=/net/mmx/mnt/app/ds1gauge
H=$APP/hmi
[ -f $P/ds1gauge ] || fail "missing $P/ds1gauge on the card"
[ -f $P/ds1keys.jar ] || fail "missing $P/ds1keys.jar on the card"
cp $P/ds1gauge /tmp/ds1k_tool && chmod 755 /tmp/ds1k_tool || fail "cannot copy tool"
T=/tmp/ds1k_tool
$T -t >> $LOG 2>&1 || fail "tool does not run"
[ -f $APP/ds1gauge ] || fail "install the ds1gauge service first (ds1gauge_install.zip)"
grep ds1gauge_restore_lsd $APP/ds1start.sh > /dev/null || fail "install the latest ds1gauge update first (it adds the recovery switch)"
[ "$($T -h $LSD/lastmode.properties)" = "$LM_ORIG" ] || fail "lastmode.properties is not the known version - nothing changed"
[ "$($T -h $LSD/bundles.properties)" = "$BU_ORIG" ] || fail "bundles.properties is not the known version - nothing changed"
CUR=$($T -h $LS)
say "lsd.sh: $CUR"
case "$CUR" in
  "$ORIG"|"$NEW"|"$OLD1"|"$OLD2") ;;
  *) fail "lsd.sh is not a version this script knows - nothing changed" ;;
esac
if [ "$CUR" != "$ORIG" ]; then
  [ -f $LS.ds1orig ] && [ "$($T -h $LS.ds1orig)" = "$ORIG" ] || fail "saved original lsd.sh.ds1orig missing or not valid - nothing changed"
fi
mount -uw /net/mmx/mnt/app || fail "cannot make /mnt/app writable"

# 1. the add-on and the two start lists, in /mnt/app/ds1gauge/hmi
mkdir -p $H || fail "cannot create $H"
cp $P/ds1keys.jar $H/ds1keys.jar.new && $T -c $P/ds1keys.jar $H/ds1keys.jar.new >> $LOG 2>&1 || fail "cannot copy ds1keys.jar"
mv -f $H/ds1keys.jar.new $H/ds1keys.jar
$T -l $LSD/lastmode.properties $H/lastmode.properties.new >> $LOG 2>&1 || fail "cannot build lastmode.properties"
[ "$($T -h $H/lastmode.properties.new)" = "$LM_NEW" ] || fail "lastmode.properties copy is not the expected file"
mv -f $H/lastmode.properties.new $H/lastmode.properties
$T -b $LSD/bundles.properties $H/bundles.properties.new >> $LOG 2>&1 || fail "cannot build bundles.properties"
[ "$($T -h $H/bundles.properties.new)" = "$BU_NEW" ] || fail "bundles.properties copy is not the expected file"
mv -f $H/bundles.properties.new $H/bundles.properties
sync
say "add-on files installed in /mnt/app/ds1gauge/hmi"

# 2. the one line in lsd.sh
if [ "$CUR" = "$NEW" ]; then
  say "lsd.sh already has the add-on line"
else
  if [ "$CUR" = "$ORIG" ]; then
    cp $LS $LS.ds1orig && [ "$($T -h $LS.ds1orig)" = "$ORIG" ] || fail "cannot back up lsd.sh"
    mkdir -p $P/backup; cp $LS $P/backup/lsd.sh
  else
    say "replacing the earlier test version - building from the saved original"
  fi
  $T -j $LS.ds1orig $LS.ds1new >> $LOG 2>&1 || { rm -f $LS.ds1new; fail "cannot build the new lsd.sh"; }
  [ "$($T -h $LS.ds1new)" = "$NEW" ] || { rm -f $LS.ds1new; fail "new lsd.sh is not the expected file"; }
  sh -n $LS.ds1new || { rm -f $LS.ds1new; fail "syntax check failed"; }
  chmod 755 $LS.ds1new
  mv -f $LS.ds1new $LS
  sync
  if [ "$($T -h $LS)" = "$NEW" ]; then
    say "lsd.sh updated and verified"
  else
    say "verify FAILED - putting the original back"
    cp $LS.ds1orig $LS.ds1new && mv -f $LS.ds1new $LS; sync
    [ "$($T -h $LS)" = "$ORIG" ] && say "original restored" || say "!!! NOT verified - put an empty file ds1gauge_restore_lsd on the card and restart !!!"
    fail "not enabled"
  fi
fi
mount -ur /net/mmx/mnt/app 2>/dev/null
rm -f $T
say "KEYS ENABLE OK - restart the MMI (hold the power knob) to activate"
sync
