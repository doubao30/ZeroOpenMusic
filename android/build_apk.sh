#!/usr/bin/env bash
# Zero Open Music Android 手工构建脚本（无需 Gradle / AndroidX）
# 依赖：JDK 17、Android SDK platform 34 与 build-tools 34.0.0
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_SDK_ROOT:-/home/user/android-sdk}"
BT="$SDK/build-tools/34.0.0"
PLATFORM="$SDK/platforms/android-34/android.jar"
JAVA_HOME="${JAVA_HOME:-/home/user/jdk17}"
export JAVA_HOME
export PATH="$JAVA_HOME/bin:$PATH"

VERSION_NAME="1.6.1"
VERSION_CODE="161"
APK_NAME="ZeroOpenMusic_v${VERSION_NAME}-android.apk"

cd "$SCRIPT_DIR"
rm -rf build
mkdir -p build/gen build/classes build/dex

"$BT/aapt2" compile --dir res -o build/compiled.zip
"$BT/aapt2" link -o build/base.apk --manifest AndroidManifest.xml -I "$PLATFORM" \
  -R build/compiled.zip --java build/gen --auto-add-overlay \
  --min-sdk-version 23 --target-sdk-version 34 \
  --version-code "$VERSION_CODE" --version-name "$VERSION_NAME"

javac -encoding UTF-8 -source 1.8 -target 1.8 -Xlint:-options \
  -classpath "$PLATFORM" -d build/classes $(find java build/gen -name '*.java')

"$BT/d8" --lib "$PLATFORM" --min-api 23 --output build/dex $(find build/classes -name '*.class')

cp build/base.apk build/unsigned.apk
(cd build && zip -q -j unsigned.apk dex/classes.dex && "$BT/zipalign" -f -p 4 unsigned.apk aligned.apk)

KEYSTORE="$SCRIPT_DIR/keystore/zeroopenmusic.jks"
if [ ! -f "$KEYSTORE" ]; then
  mkdir -p "$(dirname "$KEYSTORE")"
  keytool -genkeypair -keystore "$KEYSTORE" -alias zero -keyalg RSA -keysize 2048 \
    -validity 10000 -storepass zeroopenmusic -keypass zeroopenmusic \
    -dname "CN=Zero Open Music,O=ZeroApp,C=CN"
fi
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-key-alias zero \
  --ks-pass pass:zeroopenmusic --key-pass pass:zeroopenmusic \
  --out "build/$APK_NAME" build/aligned.apk
"$BT/apksigner" verify --print-certs "build/$APK_NAME" | head -5
echo "APK: $SCRIPT_DIR/build/$APK_NAME"
