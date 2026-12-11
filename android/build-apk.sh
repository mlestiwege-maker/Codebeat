#!/usr/bin/env bash
# Build the Codebeat Android companion APK (arm64-v8a, debug-signed so it
# can be sideloaded directly).
#
# Prerequisites (one-time):
#   * Android SDK + NDK 28.x under ~/Android/Sdk (already present on the
#     Codebeat dev machine), JDK 17+
#   * Qt 6.10.2 for Android arm64 at ~/Qt-android (installed via aqtinstall)
#
# Usage: ./build-apk.sh [build-dir]
#        ANDROID_ABI=armeabi-v7a ./build-apk.sh   # 32-bit phones (Galaxy M13 etc.)
# Default build dir: /tmp/opencode/codebeat_android_build_<ABI>
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# androiddeployqt drives Gradle, and the Gradle version bundled with
# Qt 6.10 cannot run on very new JDKs (Java 25 -> "Unsupported class file
# major version 69"). Prefer an installed JDK 21 when present.
if [ -z "${JAVA_HOME:-}" ] && [ -d /usr/lib/jvm/java-21-openjdk-amd64 ]; then
    export JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64
fi
if [ -n "${JAVA_HOME:-}" ]; then
    export PATH="$JAVA_HOME/bin:$PATH"
fi
# Target ABI: arm64-v8a (most modern phones) or armeabi-v7a (32-bit phones,
# e.g. Galaxy M13). Each ABI has its own aqt kit dir + CMake build dir.
ANDROID_ABI="${ANDROID_ABI:-arm64-v8a}"
case "$ANDROID_ABI" in
    arm64-v8a)    QT_ARCH_DIR=android_arm64_v8a ;;
    armeabi-v7a)  QT_ARCH_DIR=android_armv7 ;;
    *) echo "Unsupported ANDROID_ABI: $ANDROID_ABI" >&2; exit 1 ;;
esac
QT_ANDROID="${QT_ANDROID:-$HOME/Qt-android/6.10.2/$QT_ARCH_DIR}"
export ANDROID_SDK_ROOT="${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}"
export ANDROID_NDK_ROOT="${ANDROID_NDK_ROOT:-$ANDROID_SDK_ROOT/ndk/28.2.13676358}"
BUILD_DIR="${1:-/tmp/opencode/codebeat_android_build_$ANDROID_ABI}"

# Cross-compiled Qt needs a matching host Qt (Qt6HostInfo + build tools).
# Prefer the aqt-installed host Qt 6.10.2; the distro Qt packaging lacks
# Qt6HostInfo, so /usr is only a last-resort fallback.
if [ -z "${QT_HOST_PATH:-}" ]; then
    if [ -d "$HOME/Qt-host/6.10.2/gcc_64" ]; then
        QT_HOST_PATH="$HOME/Qt-host/6.10.2/gcc_64"
    else
        QT_HOST_PATH=/usr
    fi
fi

# aqt sometimes installs kit bin/ scripts without the executable bit.
[ -x "$QT_ANDROID/bin/qt-cmake" ] || chmod +x "$QT_ANDROID"/bin/* 2>/dev/null || true

"$QT_ANDROID/bin/qt-cmake" -S "$SCRIPT_DIR" -B "$BUILD_DIR" \
    -DQT_HOST_PATH="$QT_HOST_PATH" \
    -DANDROID_ABI="$ANDROID_ABI" \
    -DANDROID_PLATFORM=android-28 \
    -DCMAKE_BUILD_TYPE=Release

cmake --build "$BUILD_DIR" -j"$(nproc)"

# Qt 6.10 for Android generates a "<target>_make_apk" deployment target
# that runs androiddeployqt/Gradle and produces an *unsigned* release APK.
cmake --build "$BUILD_DIR" --target CodebeatCompanionApp_make_apk

UNSIGNED="$BUILD_DIR/android-build/CodebeatCompanionApp.apk"
if [ ! -f "$UNSIGNED" ]; then
    UNSIGNED="$(find "$BUILD_DIR" -name '*.apk' | head -1)"
fi

# --- Sign with the standard Android debug key so it installs directly ---
BUILD_TOOLS="$(ls -d "$ANDROID_SDK_ROOT"/build-tools/*/ | sort -V | tail -1)"
KEYSTORE="$HOME/.android/debug.keystore"
mkdir -p "$(dirname "$KEYSTORE")"
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -keystore "$KEYSTORE" -storepass android \
        -alias androiddebugkey -keypass android \
        -dname "CN=Android Debug,O=Android,C=US" \
        -keyalg RSA -keysize 2048 -validity 10000
fi
ALIGNED="$BUILD_DIR/CodebeatCompanion-$ANDROID_ABI-aligned.apk"
APK="$BUILD_DIR/CodebeatCompanion-$ANDROID_ABI.apk"
"$BUILD_TOOLS/zipalign" -f -p 4 "$UNSIGNED" "$ALIGNED"
"$BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" \
    --ks-pass pass:android --key-pass pass:android \
    --out "$APK" "$ALIGNED"
"$BUILD_TOOLS/apksigner" verify "$APK"

echo
echo "Signed APK built: $APK"
echo "Install with:  adb install -r \"$APK\""
echo "…or copy the APK to your phone and open it (allow installs from this source)."
