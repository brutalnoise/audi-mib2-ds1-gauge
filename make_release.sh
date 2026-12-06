#!/bin/sh
# Builds the program and the two release zips into release/.
set -e
cd "$(dirname "$0")"
./native/build.sh
rm -rf release/tmp && mkdir -p release/tmp/i release/tmp/u
cp -r mmi/install/mod release/tmp/i/
cp native/build/ds1gauge release/tmp/i/mod/ds1gauge_install/
cp -r mmi/uninstall/mod release/tmp/u/
mkdir -p release/tmp/u/mod/ds1gauge_install
cp native/build/ds1gauge release/tmp/u/mod/ds1gauge_install/
rm -f release/ds1gauge_install.zip release/ds1gauge_uninstall.zip
(cd release/tmp/i && zip -qr ../../ds1gauge_install.zip mod)
(cd release/tmp/u && zip -qr ../../ds1gauge_uninstall.zip mod)
rm -rf release/tmp
echo "release/ds1gauge_install.zip and release/ds1gauge_uninstall.zip ready"
