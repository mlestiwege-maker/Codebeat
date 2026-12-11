# Codebeat Companion (Android)

A slim Android app that pairs with the Codebeat desktop app on your PC over
your home Wi-Fi. The PC stays the brain — Ollama, Whisper, the conversation
store and all tools run there; the phone is a comfortable chat window into it.

- Synced conversation list (pinned/folders/timestamps from the PC store)
- Open, rename-by-reopen, delete and create conversations
- Chat with Codebeat (async replies; long local generations are fine)
- Voice input: tap 🎙, speak for 6 seconds — the recording is transcribed by
  the PC's Whisper and lands in the composer for you to review/send

Everything is free and local: no cloud, no accounts, nothing leaves your LAN.

## Install

A ready-to-install APK is built at `~/Desktop/CodebeatCompanion.apk`
(debug-signed, arm64-v8a, Android 9+). Either:

```sh
adb install -r ~/Desktop/CodebeatCompanion.apk
adb shell am start -n org.codebeat.companion/org.qtproject.qt.android.bindings.QtActivity
```

…or copy the APK to the phone (USB/file transfer) and open it, allowing
installs from that source when prompted.

## Pair with your PC

1. Start Codebeat on the PC (normal `./run_gui.sh`). The phone sync server
   listens on port 8765 by default (Settings ▸ Privacy ▸
   **Phone companion server**; `CODEBEAT_SYNC_ENABLED=0` disables it,
   `CODEBEAT_SYNC_PORT` changes the port).
2. On the PC open **Settings ▸ Phone Companion (Android)** — it shows the
   PC's LAN address (e.g. `192.168.1.50:8765`) and the pairing token
   (persisted in `data/processed/sync_token.txt`, mode 0600).
3. On the phone, enter that address + token and tap **Connect**.
   Both devices must be on the same Wi-Fi network.

The app remembers the last pairing (QSettings), so reconnecting is one tap
after the first successful pairing. Note: the PC app must be running for
chat/STT to work — the phone deliberately has no offline brain of its own.

## Rebuild the APK

Prerequisites on the PC:

- Android SDK (platforms 35/36, build-tools 35) + NDK 28.x in `~/Android/Sdk`
- Qt 6.10.2 for Android arm64-v8a in `~/Qt-android`, plus a matching host Qt
  6.10.2 in `~/Qt-host` (aqtinstall; the distro Qt lacks `Qt6HostInfo` in the
  layout CMake expects):

  ```sh
  python3 -m venv /tmp/aqtvenv && /tmp/aqtvenv/bin/pip install aqtinstall
  /tmp/aqtvenv/bin/aqt install-qt linux android 6.10.2 android_arm64_v8a -O ~/Qt-android -m qtmultimedia
  /tmp/aqtvenv/bin/aqt install-qt linux desktop 6.10.2 linux_gcc_64 -O ~/Qt-host
  ```

- JDK 21 recommended: Qt 6.10's bundled Gradle cannot run on Java 25
  ("Unsupported class file major version 69"). `build-apk.sh` auto-selects
  `/usr/lib/jvm/java-21-openjdk-amd64` when present.

Build (produces a zipaligned, debug-signed `CodebeatCompanion.apk`):

```sh
./android/build-apk.sh            # default build dir /tmp/opencode/codebeat_android_build
./android/build-apk.sh /my/build-dir
```

The same sources also build/run as a desktop app for testing
(`cmake -S android -B build && cmake --build build`); without Qt Multimedia
the microphone button is disabled but everything else works.

## Layout

| File | Role |
|---|---|
| `main.cpp` | App entry; pins dark Material style, loads `CodebeatCompanion/Main` module |
| `companion_client.*` | Network client + conversation/message models + recorder (QML-facing API) |
| `qml/Main.qml` | Settings (pairing) → chat list → chat pages |
| `qml/MicButton.qml` | 🎙 record-and-transcribe button |
| `android/AndroidManifest.xml` | Package `org.codebeat.companion`, INTERNET/RECORD_AUDIO, cleartext LAN HTTP |
| `../runtime/dashboard/phone_sync_server.*` | PC-side token-authenticated HTTP API (`/api/ping`, `/api/conversations*`, `/api/chat`, `/api/stt`) |
