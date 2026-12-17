# VoiceBox — Offline Edge AI Voice Assistant (ESP32 + Flutter + Whisper Small)

An end-to-end **100% offline edge AI voice assistant** ecosystem combining an **ESP32 / ESP32-C3** IoT microphone node (**INMP441 I2S Digital Mic** or Analog ADC Mic) with a **Flutter** companion app powered by **Sherpa-ONNX Whisper Small** (`whisper-small` int8) and **Silero VAD** for real-time **Bangla & English** speech-to-text transcription.

---

## 📁 Repository Structure

```text
.
├── esp32_firmware/
│   ├── voicebox_esp32_inmp441.ino     # ESP32 DevKit V1 + INMP441 I2S + GPIO4 Button + GPIO2 LED (Recommended)
│   └── voicebox_esp32_c3.ino          # ESP32-C3 Super Mini Analog ADC Mic firmware
├── voice_assistant/                   # Flutter Companion Application
│   ├── android/                       # Native Android Gradle setup (Gradle 8.7, AGP 8.6, NDK 28.2, MultiDex)
│   ├── assets/models/                 # Bundled offline models (tracked via Git LFS for *.onnx)
│   │   ├── small-encoder.int8.onnx    # Whisper Small encoder (~107 MB)
│   │   ├── small-decoder.int8.onnx    # Whisper Small decoder (~250 MB)
│   │   ├── small-tokens.txt           # Whisper multilingual token vocabulary
│   │   └── silero_vad.onnx            # Silero VAD speech segmentation model (~644 KB)
│   ├── lib/
│   │   └── main.dart                  # Flutter app: BLE/Wi-Fi, FIFO queue, Silero VAD, Whisper Isolate, UI
│   ├── pubspec.yaml                   # Dependencies (sherpa_onnx, path_provider, flutter_blue_plus, etc.)
│   ├── analysis_options.yaml
│   └── README.md
├── .gitattributes                     # Git LFS tracking (*.onnx)
├── .gitignore
└── README.md
```

---

## ⚡ System Architecture & Audio Pipeline

```text
 [ESP32 DevKit V1 + INMP441 + GPIO4 Button]
   ├── Wi-Fi SoftAP ("VoiceBox", ws://192.168.4.1:81) ── 640B (320 samples) 16kHz PCM + BTN_START/BTN_STOP ──┐
   └── BLE Server ("VoiceBox") ──────────────────────── 2x 320B PCM + BTN_START/BTN_STOP/STATUS ────────────┤
                                                                                                            ▼
 [Flutter App]
   Int16 LE PCM ──> Float32 [-1.0, 1.0] ──> FIFO Queue ──> Silero VAD (16kHz) ──> Background Isolate (Whisper Small, 4 threads) ──> UI
```

### How the End-to-End Pipeline Works
1. **Hardware Trigger (`GPIO 4` Hold-to-Record):**
   - When the phone is connected via **Wi-Fi** or **BLE**, holding the physical **GPIO 4** button on the ESP32 turns ON the **GPIO 2** LED, sends `BTN_START`, and streams **16 kHz, 16-bit signed mono PCM** frames (`320` samples = `640` bytes / 20 ms).
   - The Flutter app automatically enters recording state (`RECORDING VIA ESP32 BUTTON...`) and updates the live **MIC LEVEL** VU meter — no separate Start/Stop button tap is needed in the app.
2. **PCM Normalization & Sequential Queue:**
   - Incoming `Uint8List` PCM bytes are converted to normalized `Float32List` samples (`sample / 32768.0`) and pushed into a FIFO `Queue<Float32List>` (`_audioQueue`).
3. **Voice Activity Detection (`Silero VAD`):**
   - `VoiceActivityDetector` (`silero_vad.onnx`, `16 kHz`, `threshold: 0.35`, `minSpeechDuration: 0.2s`, `minSilenceDuration: 0.4s`, `maxSpeechDuration: 8.0s`) segments continuous audio into complete utterances.
4. **Non-Blocking Background Isolate (`Whisper Small`):**
   - Detected speech segments are dispatched to a dedicated Dart **background `Isolate`** (`_whisperWorkerEntry`) running `OfflineRecognizer` (`OfflineWhisperModelConfig`) with **`numThreads: 4`**.
   - Keeping inference off the main UI thread prevents UI freezes, keeps `MIC LEVEL` responsive, and ensures `BTN_START` / `BTN_STOP` events are handled instantaneously.
5. **Reliable Stop & Trailing Flush:**
   - Releasing the `GPIO 4` button turns OFF the LED and sends `BTN_STOP`.
   - The app applies a `600 ms` stop cooldown (preventing trailing in-flight BLE/Wi-Fi packets from re-triggering listening) plus a `550 ms` inactivity auto-stop timer (fallback if `BTN_STOP` is dropped), then runs `vad.flush()` so any trailing spoken words are transcribed and appended to the **Transcriptions** list.

---

## 🔌 Hardware Wiring & Firmware (`esp32_firmware/`)

### Option A: ESP32 DevKit V1 + INMP441 + Button + LED (`voicebox_esp32_inmp441.ino`) — Recommended
| Component | Pin | ESP32 GPIO | Notes |
| :--- | :--- | :--- | :--- |
| **INMP441** | `WS` (LRCLK) | `GPIO 25` | I2S Word Select |
| **INMP441** | `SCK` (BCLK) | `GPIO 32` | I2S Bit Clock |
| **INMP441** | `SD` (DOUT) | `GPIO 33` | I2S Serial Data |
| **INMP441** | `L/R` | `GND` | Left channel |
| **INMP441** | `VDD` / `GND` | `3.3V` / `GND` | Do **not** connect to 5V |
| **Push Button** | One side / Other | `GPIO 4` / `GND` | Uses `INPUT_PULLUP` (active LOW, 35 ms debounce) |
| **Status LED** | Built-in / External | `GPIO 2` | ON while recording, OFF when idle |

### Option B: ESP32-C3 Super Mini + Analog Mic (`voicebox_esp32_c3.ino`)
- **Board:** `ESP32C3 Dev Module`
- **Connections:** `OUT` → `GPIO 0` (`ADC1_CH0`), `VCC` → `3.3V`, `GND` → `GND`

### Transport Protocol Specification
- **Wi-Fi SoftAP + WebSocket:**
  - **SSID:** `VoiceBox` | **Password:** `voice1234`
  - **WebSocket:** `ws://192.168.4.1:81/` (640-byte binary PCM frames + text status/commands `BTN_START`, `BTN_STOP`, `START`, `STOP`)
- **Bluetooth Low Energy (BLE):**
  - **Advertised Name:** `VoiceBox` (for `voicebox_esp32_inmp441.ino`)
  - **Service UUID:** `12345678-1234-1234-1234-123456789000`
  - **Command Char (Write):** `12345678-1234-1234-1234-123456789001` (`START`, `STOP`, `STATUS`)
  - **Status Char (Read/Notify):** `12345678-1234-1234-1234-123456789002` (`READY`, `BTN_START`, `BTN_STOP`, `RECORDING`, `IDLE`)
  - **Audio Data Char (Notify):** `12345678-1234-1234-1234-123456789003` (two consecutive 320-byte notifications per 640-byte frame)

---

## 📱 Flutter Companion App (`voice_assistant/`)

### Key Features
- **100% Offline Multilingual AI (`whisper-small` int8):** Bundles `small-encoder.int8.onnx`, `small-decoder.int8.onnx`, `small-tokens.txt`, and `silero_vad.onnx` inside the APK and extracts them to `getApplicationSupportDirectory()/sherpa_models` on first launch.
- **3-Mode Language Switcher (Top-Right Translate Icon):**
  - **Auto (Bangla & English):** `language: ""` — auto-detects spoken Bangla or English.
  - **English (Whisper):** `language: "en"`.
  - **Bangla (Whisper):** `language: "bn"` — outputs Bangla Unicode script directly.
- **Pre-Flight Socket Diagnostics & Presets:** Verifies TCP reachability (`Socket.connect`) before WebSocket handshake, with quick presets for `192.168.4.1:81` (ESP32 AP) and custom LAN IPs.
- **Live Status & Transcript Cards:** Displays hardware button status (`HOLD ESP32 BUTTON (GPIO 4) TO SPEAK`), live mic VU meter, transport badges (`Wi-Fi Socket`, `Bluetooth`, `Whisper AI`), and 1-tap copy cards.

---

## 🛠️ Build & Setup Guide

### 1. Clone with Git LFS
The Whisper ONNX models are stored in **Git LFS**. Install Git LFS before cloning/pulling:
```bash
git lfs install
git clone https://github.com/Ifty3/voice-assistent.git
cd voice-assistent
git lfs pull
```

### 2. Flash ESP32 Firmware (Arduino IDE)
1. Install required libraries in Arduino IDE: `WebSockets` (by Markus Sattler), `WiFi`, `BLEDevice`.
2. Open `esp32_firmware/voicebox_esp32_inmp441.ino` (for ESP32 + INMP441 + Button) or `esp32_firmware/voicebox_esp32_c3.ino` (for ESP32-C3 analog mic).
3. Select the matching board (`ESP32 Dev Module` or `ESP32C3 Dev Module`) and click **Upload**.

### 3. Build Flutter Release APK
```bash
cd voice_assistant
flutter pub get
flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
```
Generated APK location:
`voice_assistant/build/app/outputs/flutter-apk/app-release.apk`

---

## 🔧 Troubleshooting
- **Wi-Fi connects to `VoiceBox` but WebSocket fails:** Turn OFF Mobile Data (LTE/5G) on Android and tap **Stay Connected** on the "No Internet Access" prompt so socket traffic routes to `192.168.4.1`.
- **BLE audio choppy or packets dropped:** Prefer **Wi-Fi Socket** mode (`Connect Wi-Fi`) for full 640-byte WebSocket frames without BLE MTU fragmentation.
- **Gradle NDK build issues on Windows:** Ensure Android NDK `28.2.13676358` is installed in Android Studio SDK Manager (`voice_assistant/android/build.gradle` pins all subprojects to `28.2.13676358`).
