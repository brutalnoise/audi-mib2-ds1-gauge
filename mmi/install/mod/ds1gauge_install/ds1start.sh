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
