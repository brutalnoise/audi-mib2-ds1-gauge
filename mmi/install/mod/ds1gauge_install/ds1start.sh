#!/bin/ksh
# DS1 gauge service launcher. Started in the background from /etc/boot/boot.sh
# (or by the install script with "now"). Never touches the screen except to
# restore it if the service stopped while the gauges were showing.
A=/mnt/app/ds1gauge
D=/mnt/ota/ds1gauge
export PATH=/proc/boot:/bin:/sbin:/usr/bin:/usr/sbin:/armle/bin:/armle/sbin:/armle/usr/bin:/armle/usr/sbin
export LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target:/armle/lib/dll:/lib:/armle/usr/lib
export IPL_CONFIG_DIR=/etc/eso/production
mkdir -p $D
L=$D/service.txt
[ "$1" = "now" ] || sleep 60
echo "launcher start ($1) $(date 2>/dev/null)" >> $L
# Recovery switch for the optional "keys" add-on: an empty file named ds1gauge_restore_lsd
# on the SD card puts back the original HMI start script saved by keys_enable
# (lsd.sh.ds1orig), verified byte for byte. It does nothing else. Takes effect at the next restart.
for m in /fs/sda0 /fs/sdb0 /net/mmx/fs/sda0 /net/mmx/fs/sdb0; do
  if [ -e $m/ds1gauge_restore_lsd ]; then
    LS=/net/mmx/mnt/app/eso/hmi/lsd/lsd.sh
    if [ -f $LS.ds1orig ]; then
      if $A/ds1gauge -c $LS $LS.ds1orig >> $L 2>&1; then
        echo "restore requested: lsd.sh is already the original" >> $L
      else
        mount -uw /net/mmx/mnt/app
        cp $LS.ds1orig $LS.ds1new && $A/ds1gauge -c $LS.ds1new $LS.ds1orig >> $L 2>&1 && mv -f $LS.ds1new $LS
        sync
        if $A/ds1gauge -c $LS $LS.ds1orig >> $L 2>&1; then echo "lsd.sh RESTORED from backup - restart the MMI" >> $L
        else echo "lsd.sh restore FAILED" >> $L; fi
        mount -ur /net/mmx/mnt/app 2>/dev/null
      fi
    else
      echo "restore requested but there is no backup (lsd.sh.ds1orig)" >> $L
    fi
    mount -uw $m 2>/dev/null; mv -f $m/ds1gauge_restore_lsd $m/ds1gauge_restore_lsd.done 2>/dev/null; sync
    break
  fi
done
# Off switch: a file named ds1gauge_off on the root of an SD card / USB stick
for m in /fs/sda0 /fs/sdb0 /fs/usb0 /net/mmx/fs/sda0 /net/mmx/fs/sdb0; do
  if [ -e $m/ds1gauge_off ]; then echo "off switch $m/ds1gauge_off found - not starting" >> $L; exit 0; fi
done
[ -e $A/disabled ] && { echo "$A/disabled found - not starting" >> $L; exit 0; }
CFG=$A/ds1gauge.cfg
IP=$(sed -n 's/^ds1_ip *= *\([0-9a-z.]*\).*/\1/p' $CFG | tail -n 1)
[ -z "$IP" ] && IP=auto
n=0
while [ $n -lt 5 ]; do
  rm -f /tmp/ds1gauge.stop
  $A/ds1gauge -d $IP $D/ds1gauge_log.txt /tmp/ds1gauge.stop $D/ds1_results.txt $CFG >> $L 2>&1
  rc=$?
  echo "service exited rc=$rc" >> $L
  if [ -e /tmp/ds1gauge.shown ]; then
    LD_LIBRARY_PATH=/eso/lib:/armle/lib:/root/lib-target /eso/bin/apps/dmdt sb 0 >> $L 2>&1
    rm -f /tmp/ds1gauge.shown
    echo "screen restored" >> $L
  fi
  [ -e /tmp/ds1gauge.stop ] && { echo "stopped on request" >> $L; break; }
  n=$((n+1)); sleep 30
done
