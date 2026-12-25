#!/bin/sh
# Builds the sample app. Run ../build.sh first. Needs JDK 17, SDK=<path to the Android SDK> and MODELS=<folder with the two gguf files and words.tsv>
set -e
MODELS=$(cd "${MODELS:?set MODELS}" && pwd); SDK=$(cd "${SDK:?set SDK to the Android SDK}" && pwd)
cd "$(dirname "$0")"
javac -version 2>&1 | grep -q "^javac 17" || { echo "needs JDK 17: the d8 of build-tools 34 fails on classes made by later ones" >&2; exit 1; }
BT=$(ls -d "$SDK"/build-tools/34.* | tail -1); JAR=$(ls "$SDK"/platforms/android-*/android.jar | tail -1)
O=../target/android; KEY=$O/test.jks
mkdir -p $O/classes $O/assets
cp ../target/armv7-unknown-linux-musleabi/release/chibi-say "$MODELS"/chibi-tts-int4.gguf "$MODELS"/chibi-yomi-int4.gguf "$MODELS"/words.tsv $O/assets/
javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -bootclasspath "$JAR" -d $O/classes $(find src -name '*.java')
"$BT/d8" --release --min-api 4 --lib "$JAR" --output $O $(find $O/classes -name '*.class')
"$BT/aapt" package -f -0 "" -A $O/assets -M AndroidManifest.xml -I "$JAR" -F $O/u.apk # stored: Android 1.6 cannot open a large compressed asset
(cd $O && "$BT/aapt" add u.apk classes.dex)
"$BT/zipalign" -f 4 $O/u.apk $O/a.apk
[ -f $KEY ] || keytool -genkeypair -keystore $KEY -storepass android -keypass android -alias test -dname CN=test -keyalg RSA -keysize 1024 -sigalg SHA1withRSA -validity 10000
"$BT/apksigner" sign --ks $KEY --ks-pass pass:android --min-sdk-version 4 --v1-signing-enabled true --v2-signing-enabled false --v3-signing-enabled false --v4-signing-enabled false --out $O/ChibiSay.apk $O/a.apk
ls -l $O/ChibiSay.apk
