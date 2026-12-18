#!/bin/sh
# Builds the program and the two release zips into release/.
set -e
cd "$(dirname "$0")"
./native/build.sh
./hmi/build.sh
rm -rf release/tmp && mkdir -p release/tmp/i release/tmp/u
cp -r mmi/install/mod release/tmp/i/
cp native/build/ds1gauge release/tmp/i/mod/ds1gauge_install/
cp -r mmi/uninstall/mod release/tmp/u/
mkdir -p release/tmp/u/mod/ds1gauge_install
cp native/build/ds1gauge release/tmp/u/mod/ds1gauge_install/
rm -f release/ds1gauge_install.zip release/ds1gauge_uninstall.zip
(cd release/tmp/i && zip -qr ../../ds1gauge_install.zip mod)
(cd release/tmp/u && zip -qr ../../ds1gauge_uninstall.zip mod)
for k in keys_enable keys_undo; do
  mkdir -p release/tmp/$k/mod/ds1keys
  cp mmi/$k/mod/command.sh release/tmp/$k/mod/
  cp native/build/ds1gauge release/tmp/$k/mod/ds1keys/
  [ $k = keys_enable ] && cp hmi/build/ds1keys.jar release/tmp/$k/mod/ds1keys/
  rm -f release/ds1$k.zip; (cd release/tmp/$k && zip -qr ../../ds1$k.zip mod)
done
rm -rf release/tmp
echo "release/: ds1gauge_install.zip ds1gauge_uninstall.zip ds1keys_enable.zip ds1keys_undo.zip ready"
