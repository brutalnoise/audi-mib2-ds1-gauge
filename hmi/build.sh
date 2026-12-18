#!/bin/sh
# Builds hmi/build/ds1keys.jar: the key add-on bundle for Audi's MIB2 menu software.
# Needs a JDK 8 or newer and python3. Compiles against our own compile-only stubs (stubs/),
# not Audi code, then converts the classes to Java 1.4 (version 48) for the MMI's J9 runtime.
set -e
cd "$(dirname "$0")"
rm -rf build && mkdir -p build/stubs build/classes
javac -nowarn --release 8 -d build/stubs $(find stubs -name '*.java')
javac -nowarn --release 8 -g:source,lines -cp build/stubs -d build/classes $(find src -name '*.java')
python3 tools/to_java14.py build/classes/ds1gauge/keys/*.class
python3 - <<'PY'
import zipfile, os
z = zipfile.ZipFile('build/ds1keys.jar', 'w', zipfile.ZIP_DEFLATED)
z.writestr('META-INF/MANIFEST.MF', 'Manifest-Version: 1.0\r\nBundle-Name: DS1Keys\r\nBundle-Version: 1.0.0\r\n\r\n')
for f in sorted(os.listdir('build/classes/ds1gauge/keys')):
    z.write('build/classes/ds1gauge/keys/' + f, 'ds1gauge/keys/' + f)
z.close()
PY
echo "built hmi/build/ds1keys.jar"
