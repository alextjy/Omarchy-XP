#!/bin/bash
# Build a local test APK with the Android SDK. Keep the signing key for upgrades.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:?Set ANDROID_HOME to your Android SDK}}
tools="$sdk/build-tools/35.0.0"
platform="$sdk/platforms/android-35/android.jar"
if [[ -n ${JAVA_HOME:-} ]]; then export PATH="$JAVA_HOME/bin:$PATH"; fi
umask 077
[[ ! -L build ]]
mkdir -p build
temp=$(mktemp -d "$PWD/build/apk.XXXXXXXX")
trap 'rm -rf -- "$temp"' EXIT
export TMPDIR="$temp"
export JAVA_TOOL_OPTIONS="-Djava.io.tmpdir=$temp -XX:-UsePerfData"
mkdir "$temp/classes" "$temp/dex"
bash ../k1/android/stage "$temp"
cp -R res/. "$temp/res/"
mkdir "$temp/res/drawable-xxxhdpi"
art=../alextjy.luna/art
cp "$art"/{omarchy,lock,shelf,desktop,bluetooth,phone,editor,tasks,folder,clipboard,search,download,keyboard,app,apps,settings,file}.png \
   ../alextjy.luna/files/art/{add,back,copy,favorite,paste,shared,trash}.png "$temp/res/drawable-xxxhdpi/"
sources=src/io/github/alextjy/luna/nearby
"$tools/aapt2" compile --dir "$temp/res" -o "$temp/res.zip"
"$tools/aapt2" link -I "$platform" -A "$temp/assets" --manifest AndroidManifest.xml --java "$temp" \
  -o "$temp/unsigned.apk" "$temp/res.zip"
javac --release 17 -encoding UTF-8 -cp "$platform" -d "$temp/classes" \
  ../k1/android/src/design/k1/*.java "$sources"/*.java "$temp/io/github/alextjy/luna/nearby/R.java"
javac --release 17 -cp "$temp/classes:$platform" -d "$temp/tests" tests/*.java
for test in tests/*Test.java; do
  name=${test##*/}
  java -cp "$temp/classes:$temp/tests:$platform" "io.github.alextjy.luna.nearby.${name%.java}"
done
jar --create --file "$temp/app.jar" -C "$temp/classes" .
"$tools/d8" --release --min-api 31 --lib "$platform" --output "$temp/dex" "$temp/app.jar"
zip -qj "$temp/unsigned.apk" "$temp/dex/classes.dex"
"$tools/zipalign" -f 4 "$temp/unsigned.apk" "$temp/aligned.apk"
key="$PWD/build/debug.p12"
if [[ ! -f $key ]]; then
  keytool -genkeypair -keystore "$temp/debug.p12" -alias luna -keyalg RSA -keysize 3072 \
    -validity 3650 -storepass android -dname "CN=Luna Nearby local build"
  mv -n "$temp/debug.p12" "$key"
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --out "$temp/nearby.apk" "$temp/aligned.apk"
"$tools/apksigner" verify "$temp/nearby.apk"
mv -fT "$temp/nearby.apk" build/luna-nearby.apk
echo "$PWD/build/luna-nearby.apk"
