#!/bin/ksh
# ds1gauge INSTALL / UPDATE  (green menu -> Run individual script)
# Installs the DS1 gauge as a background service that starts by itself at every
# MMI boot. Running it again updates the program and settings and copies the logs
# to the card. boot.sh is only changed if its size+CRC is listed in known_boot.txt,
# and the result is verified; on any problem the original is put back.
export PATH=/proc/boot:/bin:/sbin:/usr/bin:/usr/sbin:/armle/bin:/armle/sbin:/armle/usr/bin:/armle/usr/sbin:$PATH
export LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target:/armle/lib/dll:/lib:/armle/usr/lib
SD=/net/mmx/fs/sda0
[ -f /fs/sda0/mod/command.sh ] && SD=/fs/sda0
mount -uw "$SD" 2>/dev/null
P=$SD/mod/ds1gauge_install
LOG=$P/install_log.txt
say() { echo "$*" >> $LOG; }
fail() { say "ABORTED: $*"; mount -ur /net/mmx/mnt/app 2>/dev/null; mount -ur /net/mmx/mnt/system 2>/dev/null; rm -f /tmp/ds1g_tool /tmp/ds1g_chk; sync; exit 1; }
say ""
say "=== ds1gauge install $(date 2>/dev/null) ==="
APP=/net/mmx/mnt/app/ds1gauge
BOOT=/net/mmx/mnt/system/etc/boot/boot.sh
for f in ds1gauge ds1gauge.cfg ds1start.sh known_boot.txt; do
  [ -f $P/$f ] || fail "missing $P/$f on the card"
done

# 1. the program runs at all (it is also the boot-file tool)
cp $P/ds1gauge /tmp/ds1g_tool && chmod 755 /tmp/ds1g_tool || fail "cannot copy program to /tmp"
/tmp/ds1g_tool -t >> $LOG 2>&1 || fail "program does not run on this MMI"
T=/tmp/ds1g_tool
known() { grep "^$1 $2 " $P/known_boot.txt > /dev/null; }

# 2. what state is boot.sh in?
set -- $($T -h $BOOT); SZ=$1; CRC=$2
say "boot.sh: $SZ bytes, crc $CRC"
if grep ds1gauge $BOOT > /dev/null; then
  $T -r $BOOT /tmp/ds1g_chk >> $LOG 2>&1 || fail "boot.sh has ds1gauge text this installer does not recognise - not touching it"
  set -- $($T -h /tmp/ds1g_chk); known $1 $2 || fail "boot.sh (without the ds1gauge line) is not a known version"
  BSTATE=hooked; say "boot.sh already has the ds1gauge line"
elif known $SZ $CRC; then
  BSTATE=orig; say "boot.sh is a known original: $(grep "^$SZ $CRC " $P/known_boot.txt)"
else
  cp $BOOT $P/your_boot.sh 2>/dev/null
  fail "boot.sh ($SZ $CRC) is not in known_boot.txt - nothing changed. A copy is in mod/ds1gauge_install/your_boot.sh; see docs/PORTING.md"
fi

# 3. stop a running service (it hides the gauges first)
touch /tmp/ds1gauge.stop; sleep 3

# 4. program, launcher and settings to /mnt/app/ds1gauge
mount -uw /net/mmx/mnt/app || fail "cannot make /mnt/app writable"
mkdir -p $APP || fail "cannot create $APP"
for f in ds1gauge ds1start.sh ds1gauge.cfg; do
  cp $P/$f $APP/$f.new || fail "copy $f"
  $T -c $APP/$f.new $P/$f >> $LOG 2>&1 || fail "verify $f"
  mv -f $APP/$f.new $APP/$f || fail "rename $f"
done
chmod 755 $APP/ds1gauge $APP/ds1start.sh
# optional: your own logo for the cluster page (mod/ds1gauge_install/logo.bmp)
if [ -f $P/logo.bmp ]; then
  cp $P/logo.bmp $APP/logo.bmp.new && $T -c $APP/logo.bmp.new $P/logo.bmp >> $LOG 2>&1 && mv -f $APP/logo.bmp.new $APP/logo.bmp && say "logo.bmp installed" || say "logo.bmp could not be copied - the cluster shows boost instead"
fi
rm -f $APP/disabled
sync
mount -ur /net/mmx/mnt/app 2>/dev/null
/mnt/app/ds1gauge/ds1gauge -t >> $LOG 2>&1 || fail "installed program does not run from /mnt/app"
mkdir -p /mnt/ota/ds1gauge || fail "cannot create /mnt/ota/ds1gauge"
say "program installed in /mnt/app/ds1gauge, logs in /mnt/ota/ds1gauge"

# 5. boot hook: one background line before startup.sh
if [ $BSTATE = orig ]; then
  mkdir -p $P/backup; cp $BOOT $P/backup/boot.sh 2>/dev/null
  mount -uw /net/mmx/mnt/system || fail "cannot make /mnt/system writable"
  cp $BOOT $BOOT.ds1orig && $T -c $BOOT.ds1orig $BOOT >> $LOG 2>&1 || fail "cannot back up boot.sh"
  $T -i $BOOT $BOOT.ds1new >> $LOG 2>&1 || { rm -f $BOOT.ds1new; fail "cannot build new boot.sh"; }
  sh -n $BOOT.ds1new || { rm -f $BOOT.ds1new; fail "syntax check of new boot.sh failed"; }
  chmod 755 $BOOT.ds1new
  mv -f $BOOT.ds1new $BOOT
  sync
  if $T -r $BOOT /tmp/ds1g_chk >> $LOG 2>&1 && $T -c /tmp/ds1g_chk $BOOT.ds1orig >> $LOG 2>&1; then
    say "boot.sh updated and verified"
  else
    say "boot.sh verify FAILED - putting the original back"
    cp $BOOT.ds1orig $BOOT.ds1new && mv -f $BOOT.ds1new $BOOT; sync
    $T -c $BOOT $BOOT.ds1orig >> $LOG 2>&1 && say "original boot.sh restored" || say "!!! boot.sh NOT verified - do not reboot, ask for help with install_log.txt !!!"
    fail "boot hook not installed"
  fi
  mount -ur /net/mmx/mnt/system 2>/dev/null
fi

# 6. logs from earlier runs to the card
mkdir -p $P/logs
cp /mnt/ota/ds1gauge/* $P/logs/ 2>/dev/null

# 7. start the service now (no reboot needed)
rm -f /tmp/ds1gauge.stop /tmp/ds1g_tool /tmp/ds1g_chk
sh /mnt/app/ds1gauge/ds1start.sh now > /dev/null 2>&1 &
say "service started - double-tap the cruise stalk (or blip the throttle 3x standing still) to show/hide"
say "INSTALL OK"
sync
