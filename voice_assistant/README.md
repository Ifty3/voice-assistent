# VoiceBox Flutter Companion App (Sherpa-ONNX Whisper Base + Silero VAD)

The offline mobile companion application for the VoiceBox ESP32 microphone ecosystem. Connects simultaneously or independently via **Wi-Fi WebSocket** and **Bluetooth Low Energy (BLE)**, normalizes incoming 16 kHz 16-bit PCM streams, segments speech with **Silero VAD**, and transcribes both **Bangla & English** fully on-device using **Sherpa-ONNX Whisper Base (INT8)**.

---

## 📁 App Directory Architecture

```text
voice_assistant/
├── android/
│   ├── app/
│   │   ├── build.gradle                     # compileSdk 36, minSdk 24, targetSdk 34, MultiDex, R8 disabled
│   │   ├── proguard-rules.pro               # Native reflection & plugin preservation rules
│   │   └── src/main/
│   │       ├── AndroidManifest.xml          # Wi-Fi/Internet, BLE (Android <=11 & 12+), cleartext WS allowed
│   │       ├── kotlin/com/example/voice_assistant/MainActivity.kt
│   │       └── res/                         # Adaptive launcher icons & Material styles
│   ├── gradle/wrapper/gradle-wrapper.properties  # Gradle 8.7
│   ├── build.gradle                         # Pinned subproject NDK 28.2.13676358
│   ├── gradle.properties                    # -Xmx4G heap, AndroidX, IPv4 stack
│   └── settings.gradle                      # AGP 8.6.0 + Kotlin 1.9.24
├── assets/models/                           # Bundled ONNX models (LFS-tracked *.onnx)
│   ├── base-encoder.int8.onnx               # Whisper Base INT8 encoder (~27.8 MiB)
│   ├── base-decoder.int8.onnx               # Whisper Base INT8 decoder (~124.6 MiB)
│   ├── base-tokens.txt                      # Whisper multilingual tokens (~798 KiB)
│   └── silero_vad.onnx                      # Silero VAD speech detector (~629 KiB)
├── lib/
│   └── main.dart                            # Complete UI, Wi-Fi + BLE clients, FIFO queue, VAD & Whisper STT
├── pubspec.yaml                             # sherpa_onnx, flutter_blue_plus, path_provider, permission_handler
├── pubspec.lock
├── analysis_options.yaml
└── README.md
```

---

## 🧠 Why This App Switched From Vosk to Sherpa-ONNX Whisper Base + Silero VAD

| Criterion | Previous Vosk (`vosk_flutter` 0.3.x) | Current **Sherpa-ONNX Whisper Base (INT8) + Silero VAD** |
| :--- | :--- | :--- |
| **Bangla + English Together** | Official Kaldi 0.3.x builds lacked a ready Bangla model and could not auto-detect bilingual speech in one model. | Single unified multilingual model supports **Auto (Bangla & English)**, pure **English**, and pure **Bangla** out of the box. |
| **Sentence Accuracy (WER)** | Struggled with natural pauses, accents, and noisy mic signals without grammar constraints. | Transformer decoder uses full utterance context, drastically lowering WER and producing natural punctuation and capitalization. |
| **Noise & CPU Control** | Continuously ran decoding on empty room hiss / static. | **Silero VAD** (`~629 KiB`) checks audio chunks in `<1 ms`; **Whisper runs only when real human speech is segmented**, saving battery and preventing false hallucinations. |
| **Mobile Runtime** | Required Java/JNA wrapper (`com.sun.jna`) and Android-only MethodChannel round trips. | Uses direct **`dart:ffi`** (`sherpa_onnx` -> ONNX Runtime C API with INT8 ARM NEON acceleration) — zero JNA classloader or `MethodChannel` overhead. |

---

## ⚙️ Internal Audio & Recognition Pipeline (`lib/main.dart`)

1. **Startup Asset Extraction (`_initSherpaEngine`):**
   - Initializes native FFI bindings via `sherpa_onnx.initBindings()`.
   - Copies `base-encoder.int8.onnx`, `base-decoder.int8.onnx`, `base-tokens.txt`, and `silero_vad.onnx` into `getApplicationSupportDirectory()/sherpa_models` (only rewritten when missing or byte size mismatches).
   - Configures `OfflineRecognizer` (`OfflineWhisperModelConfig`, `numThreads: 2`, `task: 'transcribe'`) and `VoiceActivityDetector` (`SileroVadModelConfig`, `threshold: 0.35`, `minSilenceDuration: 0.4`, `minSpeechDuration: 0.2`, `windowSize: 512`, `maxSpeechDuration: 8.0`, 60s ring buffer).
2. **Dual-Transport Reception (`_connectWifi` & `_connectBle`):**
   - **Wi-Fi WebSocket (Primary):** Pre-flight TCP check (`Socket.connect` with 4s timeout) detects cellular routing interference early, then opens `ws://<espIp>:<espPort>/` (`pingInterval: 3s`) and feeds binary PCM chunks into `_feedAudioChunkToPipeline()`. Custom IP/Port presets are accessible via the AppBar Ethernet settings sheet (`192.168.4.1:81` AP mode & router preset).
   - **Bluetooth Low Energy (Control + Automatic Fallback):** Scans for `VoiceBox-CTRL` (Service `12345678-1234-1234-1234-123456789000`), requests `MTU 512`, writes `START`/`STOP`/`STATUS` commands (`...9001`), subscribes to device status (`...9002`), and listens on Audio Char (`...9003`) whenever Wi-Fi WebSocket is disconnected (`if (!isWifiConnected && bytes.isNotEmpty)`).
3. **PCM Conversion & RMS Meter (`_feedAudioChunkToPipeline`):**
   - Converts incoming 16-bit Little-Endian `Uint8List` PCM bytes to normalized `Float32List` (`sample / 32768.0`) while computing RMS energy to animate the live **MIC LEVEL** bar (`LinearProgressIndicator`).
4. **Sequential FIFO Queue (`_audioQueue` -> `_processAudioQueue`):**
   - Buffers normalized float frames into `Queue<Float32List>` and guards execution with `_isProcessingQueue` so VAD and Whisper never execute concurrently.
5. **VAD Segmentation -> Whisper Decoding -> Screen Output (`_decodeAvailableSegments`):**
   - Feeds frames to `_vad!.acceptWaveform(samples)`.
   - When `_vad!.isDetected()` flips active, the live status banner updates (`Speech detected by Silero VAD...`).
   - Once Silero VAD emits a finished speech segment (`!_vad!.isEmpty()`), `_recognizer!.createStream()` -> `acceptWaveform(16000)` -> `decode()` -> `getResult()` produces the transcribed text and `_handleRecognizedText()` inserts a card at the top of the **Transcriptions** list with language badge (`Bangla` / `English`), timestamp, `SelectableText`, and 1-tap **Copy**.
6. **Clean Stop Finalization (`_stopListening`):**
   - Sends `STOP` to both BLE and WebSocket, waits for `_isProcessingQueue` to finish, invokes `_vad!.flush()`, decodes any final trailing audio segment, and resets VAD cleanly.

---

## 📡 ESP32 Connection Credentials & Step-by-Step Usage

| Parameter | Value |
| :--- | :--- |
| **ESP32 Wi-Fi SSID** | `VoiceBox` |
| **ESP32 Wi-Fi Password** | `voice1234` |
| **Default WebSocket Endpoint** | `ws://192.168.4.1:81/` (IP: `192.168.4.1`, Port: `81`) |
| **Bluetooth BLE Device Name** | `VoiceBox-CTRL` |
| **BLE GATT Service / Chars** | Service `...9000`, Cmd `...9001`, Status `...9002`, Audio `...9003` |

### How to Connect & Transcribe
1. **Wi-Fi Mode (Recommended for highest clarity):**
   - Connect your phone's Wi-Fi to **`VoiceBox`** (Password: **`voice1234`**).
   - Tap **Stay Connected** on Android's *"No Internet"* alert and **turn OFF Mobile Data** so local TCP packets reach `192.168.4.1:81`.
   - Open the app and tap **Connect Wi-Fi** (custom IP/Port can also be configured via the top-right ethernet button).
2. **Bluetooth BLE Mode (No Wi-Fi needed):**
   - Enable Bluetooth on your phone (and Location if Android <= 11).
   - Inside the app, tap **Connect BLE** — the app scans for **`VoiceBox-CTRL`**, pairs over GATT, and receives BLE audio automatically when Wi-Fi is disconnected.
3. **Dual Mode (Wi-Fi + BLE):**
   - Connecting both links in the app automatically sends `START`/`STOP` commands on both transports and streams high-bandwidth audio over Wi-Fi WebSocket (`!isWifiConnected` prevents double-feeding from BLE).
4. **Recording & Printing:**
   - Choose **`Auto (Bangla & English)`**, **`English (Whisper)`**, or **`Bangla (Whisper)`** from the top-right translate menu.
   - Tap **START WHISPER LISTENING**, watch the live **MIC LEVEL** meter, and let Silero VAD + Whisper Base print full sentences cleanly into the **Transcriptions** list (or tap **STOP STREAMING / RECORDING** to flush trailing audio).

---

## 🎨 App UI Highlights
- **Dark & Light Material 3 Theme** (`ThemeMode.system`) with clean slate-dark palette (`#0F172A` / `#1E293B`).
- **Advisory Banner:** Dismissible tip reminding Android users to disable Mobile Data while connected to the routerless `"VoiceBox"` Wi-Fi AP.
- **Hardware Status Card:** Real-time **MIC LEVEL** progress bar + live indicator badges for **`Wi-Fi Socket`**, **`Bluetooth`**, and **`Whisper AI`**.
- **Language Selector (Translate Icon):** Switch between **Auto (Bangla & English)** (`""`), **English (`"en"`)**, and **Bangla (`"bn"`)** live without restarting the app via `_recognizer!.setConfig(...)`.
- **Transcript History Cards:** Color-coded badges (`Orange` for Bangla, `Green` for English), timestamps, clear-all trash action, and 1-tap clipboard copy.

---

## 🛠️ Android Configuration & Resolved Issues

1. **Android 12+ & Legacy BLE Permissions (`AndroidManifest.xml`):**
   - Configures `BLUETOOTH` / `BLUETOOTH_ADMIN` / `ACCESS_FINE_LOCATION` / `ACCESS_COARSE_LOCATION` for `maxSdkVersion="30"` and `BLUETOOTH_SCAN` (`neverForLocation`) + `BLUETOOTH_CONNECT` for Android 12+ (`API 31+`), plus `usesCleartextTraffic="true"` for local `ws://` sockets.
2. **`ClassNotFoundException: Landroid/content/Context;` Prevention (`pubspec.lock`):**
   - Keeps `path_provider_android: 2.2.23` (avoiding `2.3.x` experimental `package:jni` crashes in release builds).
3. **Gradle 8.7 + AGP 8.6 + NDK 28.2 Alignment:**
   - Enforces `ndkVersion = '28.2.13676358'` across all Android plugin subprojects (`android/build.gradle`) and configures `multiDexEnabled true` + `minifyEnabled false` in `android/app/build.gradle`.
4. **Git LFS `.onnx` Check:**
   - Verify `voice_assistant/assets/models/*.onnx` are full multi-megabyte binaries (~28 MiB, ~125 MiB, ~629 KiB) and **not** ~130-byte Git LFS text pointer files before building (`git lfs pull`).

---

## 📦 Verification & Build Commands

```bash
cd voice_assistant
flutter pub get
flutter analyze
flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
```

Output APK:
`voice_assistant/build/app/outputs/flutter-apk/app-release.apk`
