# VoiceBox — Offline Edge AI Voice Assistant (ESP32 + Flutter + Whisper AI)

**VoiceBox** is a 100% offline, edge-AI speech-to-text voice assistant ecosystem pairing **ESP32 / ESP32-C3** wireless microphone nodes with a **Flutter** Android companion app powered by **Sherpa-ONNX Whisper Base (`whisper-base` INT8)** and **Silero VAD** for accurate, real-time **Bangla & English** voice transcription without cloud APIs.

---

## 📁 Complete Repository Structure

```text
.
├── esp32_firmware/
│   ├── voicebox_esp32_c3.ino                # ESP32-C3 Super Mini firmware (MAX9814 / Analog ADC on GPIO 0)
│   └── voicebox_esp32_inmp441.ino           # Classic ESP32 firmware (INMP441 I2S Digital Mic on GPIO 25/32/33)
├── voice_assistant/                         # Flutter Companion App
│   ├── android/
│   │   ├── app/
│   │   │   ├── build.gradle                 # compileSdk 36, minSdk 24, targetSdk 34, MultiDex, R8 disabled
│   │   │   ├── proguard-rules.pro           # Native/reflection keep rules
│   │   │   └── src/main/
│   │   │       ├── AndroidManifest.xml      # BLE (API <=30 & 31+), Wi-Fi/Internet, cleartext local WS
│   │   │       ├── kotlin/.../MainActivity.kt
│   │   │       └── res/                     # Adaptive launcher icons & themes
│   │   ├── gradle/wrapper/gradle-wrapper.properties  # Gradle 8.7
│   │   ├── build.gradle                     # Subproject NDK 28.2.13676358 enforcement
│   │   ├── gradle.properties                # JVM heap 4GB, AndroidX, IPv4 preference
│   │   └── settings.gradle                  # AGP 8.6.0 & Kotlin 1.9.24
│   ├── assets/models/                       # Bundled offline models (tracked via Git LFS for *.onnx)
│   │   ├── base-encoder.int8.onnx           # Whisper Base INT8 encoder (~27.8 MiB / 29.1 MB)
│   │   ├── base-decoder.int8.onnx           # Whisper Base INT8 decoder (~124.6 MiB / 130.7 MB)
│   │   ├── base-tokens.txt                  # Whisper multilingual BPE vocabulary (~798 KiB)
│   │   └── silero_vad.onnx                  # Silero VAD voice segmentation model (~629 KiB)
│   ├── lib/
│   │   └── main.dart                        # Full UI, Wi-Fi WebSocket + BLE clients, FIFO Queue, VAD & Whisper
│   ├── pubspec.yaml                         # sherpa_onnx, flutter_blue_plus, path_provider, permission_handler
│   ├── pubspec.lock
│   ├── analysis_options.yaml
│   └── README.md                            # In-depth Flutter app & engine documentation
├── .gitattributes                           # Git LFS tracking rule (*.onnx)
├── .gitignore
└── README.md
```

---

## 🧠 Why Sherpa-ONNX Whisper Base + Silero VAD Over Vosk?

Earlier iterations tested **Vosk** (`vosk_flutter` with Kaldi models). While Vosk is very lightweight (~40 MB), migrating to **Sherpa-ONNX + Whisper Base (INT8) + Silero VAD** solves fundamental limitations for real-world hardware microphone streaming and bilingual (**Bangla + English**) usage:

| Feature / Metric | **Vosk (Kaldi HMM-DNN)** | **Sherpa-ONNX Whisper Base (INT8) + Silero VAD** |
| :--- | :--- | :--- |
| **Multilingual & Bangla Support** | Relies on separate per-language Kaldi graphs; official Kaldi 0.3.x registry lacks a ready-to-use Bengali model and switching languages requires swapping entire models. | Natively multilingual (~99 languages) in **one single unified model** — supports **`Auto (Bangla & English)`**, **`English`**, and **`Bangla`** seamlessly on the fly via config switching. |
| **Accuracy & Context (WER)** | N-gram / limited grammar decoding struggles on conversational phrasing, accents, and mixed code-switching speech. | **680,000+ hours** Transformer encoder-decoder predicts words using full sentence context, producing substantially lower Word Error Rate (WER) plus proper punctuation and capitalization. |
| **Noise & Mic Tolerance** | Sensitive to electret hiss, ambient fan/room noise, and ADC RF ripple; background static easily causes garbage tokens or dropped words. | Trained across diverse noisy audio; paired with **Silero VAD** (`~629 KiB`, `<1 ms` per chunk), silence/hum is stripped cleanly before inference runs. |
| **Battery & CPU Efficiency** | Continuously decodes every silent frame at full rate. | **Silero VAD** acts as a zero-overhead gatekeeper: the heavy Whisper Transformer remains **100% idle during silence** and only wakes on real speech segments (`0.2s–8.0s`). |
| **Mobile INT8 Speed** | Fixed Kaldi pipeline. | Dynamic **INT8 quantization** cuts Whisper Base footprint by ~50% (`~153 MiB` total ONNX weights vs >300 MB FP32) and runs accelerated ARM NEON SIMD operations via **ONNX Runtime** fully offline on-device. |
| **Privacy & Latency** | Offline. | **100% offline** — zero audio ever leaves the phone, zero internet latency, works even while connected to the ESP32 AP with no internet access. |

---

## 🔌 Hardware Wiring & Firmware Setup (`esp32_firmware/`)

The repository provides two dedicated Arduino firmwares matching your hardware choice:

### Option 1: ESP32-C3 Super Mini + MAX9814 Analog Microphone
Use **[esp32_firmware/voicebox_esp32_c3.ino](file:///home/sufi/Downloads/bhaia/esp32_firmware/voicebox_esp32_c3.ino)** (`Board: ESP32C3 Dev Module`).

| **MAX9814 Pin** | **ESP32-C3 Super Mini Pin** | **Notes** |
| :--- | :--- | :--- |
| `OUT` | **`GPIO 0`** (`ADC1_CH0`) | Uses **ADC1** (`MIC_PIN 0`). ADC2 is disabled by ESP32 hardware when Wi-Fi is active; ADC1 works safely alongside Wi-Fi. |
| `VDD` | **`3.3V`** | Stable regulated 3.3V power rail. |
| `GND` | **`GND`** | Common ground. |
| `GAIN` | **`VDD`** *(recommended)* or Floating | Connecting `GAIN` to `VDD` sets **40 dB** gain (prevents clipping close speech); `GND` sets 50 dB; floating sets 60 dB. |
| `AR` | Floating *(default)* or `GND` | Attack/Release timing control. |

> **Hardware Tip for Analog Mic:** Placing a small `100 nF` ceramic capacitor between `GPIO 0` and `GND` near the ESP32-C3 pin helps suppress high-frequency 2.4 GHz Wi-Fi switching ripple on analog lines.

---

### Option 2: Classic ESP32 + INMP441 I2S Digital Microphone *(Recommended for Best Audio)*
Use **[esp32_firmware/voicebox_esp32_inmp441.ino](file:///home/sufi/Downloads/bhaia/esp32_firmware/voicebox_esp32_inmp441.ino)** (`Board: ESP32 Dev Module`). Digital I2S bypasses the internal analog ADC completely, eliminating 2.4 GHz Wi-Fi RF static.

| **INMP441 Pin** | **Classic ESP32 Pin** | **Firmware Constant** | **Function / Notes** |
| :--- | :--- | :--- | :--- |
| `WS` (LRCLK) | **`GPIO 25`** | `#define I2S_WS 25` | I2S Word Select / Left-Right Clock |
| `SCK` (BCLK) | **`GPIO 32`** | `#define I2S_SCK 32` | I2S Bit Clock |
| `SD` (DOUT) | **`GPIO 33`** | `#define I2S_SD 33` | I2S Serial Digital Audio Out |
| `L/R` | **`GND`** | `I2S_CHANNEL_FMT_ONLY_LEFT` | **Mandatory:** Tie to `GND` so INMP441 transmits on the Left channel matching firmware config. |
| `VDD` | **`3.3V`** | — | **3.3V only** (do not connect to 5V!). |
| `GND` | **`GND`** | — | Common ground. |

- **Audio Conversion Inside Firmware:** Captures 32-bit raw I2S samples at **16,000 Hz** (`I2S_NUM_0`, 8 DMA buffers × 256 samples) and downshifts (`i2sBuffer[i] >> 14`, clamped `[-32768, 32767]`) into clean **16-bit signed PCM** frames (`320` samples = `640` bytes / `20 ms`).

---

## 🔄 End-to-End Transport & Voice Printing Pipeline

Both firmwares expose **simultaneous Dual-Transport** connectivity, and the Flutter companion app works over **Wi-Fi WebSocket**, **Bluetooth Low Energy (BLE)**, or **both connected together**:

```text
 [ESP32 Mic Node]
   ├── Wi-Fi SoftAP ("VoiceBox", pass "voice1234") ─► WebSocket ws://192.168.4.1:81/ (640B binary frames)
   └── BLE ("VoiceBox-CTRL") ─────────────────────────► Control (START/STOP/STATUS) + 2x 320B Audio Notify
                                                                   │
                                                                   ▼
 [Flutter Companion App] (voice_assistant/lib/main.dart)
   ├── Auto-Priority Selector: Uses Wi-Fi WebSocket stream when connected; falls back to BLE audio if Wi-Fi is off
   ├── Int16 LE -> Float32 [-1.0, 1.0] Normalization + Live RMS VU Meter
   ├── Sequential FIFO Audio Queue (_audioQueue -> _processAudioQueue)
   ├── Silero VAD (16kHz, window 512, threshold 0.35, max speech 8.0s)
   └── Whisper Base INT8 OfflineRecognizer ──► Prints Timestamped English / Bangla Cards onto UI
```

### Transport Protocol Details

| Transport | Configuration / UUID | Role |
| :--- | :--- | :--- |
| **Wi-Fi Access Point** | SSID: `VoiceBox`, Password: `voice1234`, IP: `192.168.4.1` | Local zero-router AP created by ESP32. |
| **Wi-Fi WebSocket** | `ws://192.168.4.1:81/` (custom IP/Port editable in app) | Streams raw `640`-byte PCM binary packets (`20 ms` each); accepts `START` / `STOP` text commands; sends `READY`. |
| **BLE Device Name** | `VoiceBox-CTRL` | Advertised peripheral name scanned by `flutter_blue_plus`. |
| **BLE Service UUID** | `12345678-1234-1234-1234-123456789000` | Primary VoiceBox GATT service. |
| **BLE Command Char** | `12345678-1234-1234-1234-123456789001` *(Write / Write NR)* | Sends `START`, `STOP`, or `STATUS` from the app to ESP32. |
| **BLE Status Char** | `12345678-1234-1234-1234-123456789002` *(Read / Notify)* | Reports live firmware state (`READY`, `RECORDING`, `IDLE`). |
| **BLE Audio Char** | `12345678-1234-1234-1234-123456789003` *(Notify)* | Streams two `320`-byte PCM packets per `20 ms` frame when Wi-Fi WebSocket is not active (`!isWifiConnected`). |

### How Spoken Voice Prints on Screen
1. **Connect:** Connect via **Connect Wi-Fi** (verified first with a 4-second raw TCP `Socket.connect` pre-flight check) and/or **Connect BLE**.
2. **Start Listening:** Tap **START WHISPER LISTENING**. The app clears old buffers, resets VAD, and sends `START` to BLE and WebSocket.
3. **Live Detection & Printing:** As ESP32 streams 16 kHz audio, the **MIC LEVEL** VU bar reacts in real time. Once **Silero VAD** detects speech (`threshold: 0.35`, `minSpeechDuration: 0.2s`), status changes to `Speech detected by Silero VAD...`. When a sentence pause (`minSilenceDuration: 0.4s`) or `8.0s` cap completes, **Whisper Base** decodes the speech segment offline and prints the text card cleanly into **Transcriptions** with language badge (`English` / `Bangla`), timestamp (`HH:MM:SS`), selectable text, and a 1-tap **Copy** button.
4. **Stop Flush:** Tapping **STOP STREAMING / RECORDING** sends `STOP`, drains all remaining queued frames in `_audioQueue`, runs `_vad!.flush()`, and transcribes trailing words so no end-of-sentence speech is lost.

---

## 🛠️ Setup, Flashing & Build Guide

### 1. Clone Repository (With Git LFS for `.onnx` Models)
Whisper and VAD `.onnx` weights are stored using **Git LFS**. Make sure Git LFS is installed before cloning so model files download as full binaries rather than 130-byte pointers:
```bash
git lfs install
git clone https://github.com/Ifty3/voice-assistent.git
cd voice-assistent
git lfs pull
```

### 2. Flash ESP32 Firmware (Arduino IDE)
1. Install ESP32 board support in Arduino IDE Boards Manager.
2. Install Library: **`WebSockets` by Markus Sattler** (plus built-in `WiFi` and `BLEDevice` / `driver/i2s.h`).
3. Open your target sketch:
   - Classic ESP32 + INMP441 ➔ **[esp32_firmware/voicebox_esp32_inmp441.ino](file:///home/sufi/Downloads/bhaia/esp32_firmware/voicebox_esp32_inmp441.ino)** (`Board: ESP32 Dev Module`)
   - ESP32-C3 + MAX9814 ➔ **[esp32_firmware/voicebox_esp32_c3.ino](file:///home/sufi/Downloads/bhaia/esp32_firmware/voicebox_esp32_c3.ino)** (`Board: ESP32C3 Dev Module`)
4. Click **Upload** and verify `VOICEBOX (DUAL-TRANSPORT) READY` in Serial Monitor (`115200` baud).

### 3. Verify & Build Flutter Companion App
```bash
cd voice_assistant
flutter pub get
flutter analyze
flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
```
Generated APK path: `voice_assistant/build/app/outputs/flutter-apk/app-release.apk`

---

## 📱 ESP32 Credentials & How to Connect Step by Step

Both ESP32 firmwares broadcast the exact same credentials automatically on boot:

| Setting | Value |
| :--- | :--- |
| **Wi-Fi Network Name (SSID)** | `VoiceBox` |
| **Wi-Fi Password** | `voice1234` |
| **ESP32 AP IP & Port** | `192.168.4.1` : `81` (`ws://192.168.4.1:81/`) |
| **Bluetooth BLE Device Name** | `VoiceBox-CTRL` |

### Method 1: Connecting via Wi-Fi (Highest Audio Quality — Recommended)
1. Power on your ESP32 board (wait ~2 seconds for `VOICEBOX (DUAL-TRANSPORT) READY`).
2. On your Android phone, open **Phone Settings → Wi-Fi** and connect to:
   - **SSID:** `VoiceBox`
   - **Password:** `voice1234`
3. When Android shows *"No Internet Access"*, tap **Stay Connected**, and temporarily turn **OFF Mobile Data (LTE/5G)** (otherwise Android routes `192.168.4.1` traffic over cellular data and causes a timeout).
4. Open the **Voice Assistant** app, select your language mode from the top-right translate icon (`Auto (Bangla & English)`, `English (Whisper)`, or `Bangla (Whisper)`), and tap **Connect Wi-Fi** (or use the top-right ethernet icon to set a custom IP/Port).
5. Once `Wi-Fi Socket` turns green (`Active: Wi-Fi WebSocket`), tap **START WHISPER LISTENING** and speak!

### Method 2: Connecting via Bluetooth Low Energy (BLE Only)
1. Power on your ESP32 board and turn **ON Bluetooth** (and Location on Android 11 or below) on your phone.
2. Open the **Voice Assistant** app and tap **Connect BLE** (do **not** pair manually from Android system settings; the app auto-scans for `VoiceBox-CTRL` over GATT).
3. Wait until `Bluetooth` turns green (`Active: Bluetooth BLE`), tap **START WHISPER LISTENING**, and speak. Audio automatically streams over BLE (`...9003`).

### Method 3: Connecting Both Wi-Fi + BLE Together
- Connect **both** `VoiceBox` Wi-Fi and `VoiceBox-CTRL` BLE inside the app.
- The app sends `START` / `STOP` reliably across both channels, and automatically uses **Wi-Fi WebSocket** for uncompressed 640-byte audio frames while keeping BLE connected for status telemetry (`if (!isWifiConnected)` guards duplicate audio).

### Finishing & Copying Text
- After a brief pause (`0.4s`), Silero VAD automatically triggers Whisper Base to print your spoken sentence on screen under **Transcriptions**.
- Tap **STOP STREAMING / RECORDING** when done to flush any remaining words and tap the **Copy** icon on any card to copy the text.
