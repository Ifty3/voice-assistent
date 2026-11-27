# VoiceBox — Offline Edge AI Voice Assistant (ESP32 + Flutter + Whisper)

An end-to-end offline edge AI voice assistant ecosystem combining **ESP32 / ESP32-C3** IoT microphone nodes (Analog ADC or **INMP441 I2S Digital Mic**) with a **Flutter** companion app powered by **Sherpa-ONNX Whisper Base** (`whisper-base` int8) and **Silero VAD** for real-time **Bangla & English** speech-to-text transcription.

---

## 📁 Repository Structure

```text
.
├── esp32_firmware/
│   ├── voicebox_esp32_c3.ino          # Dual-transport (BLE + Wi-Fi WebSocket) ADC mic firmware for ESP32-C3
│   └── voicebox_esp32_inmp441.ino     # Dual-transport INMP441 I2S digital mic firmware (ESP32 & ESP32-C3)
├── voice_assistant/                   # Flutter Companion Application
│   ├── android/                       # Android Gradle setup (Gradle 8.7, AGP 8.6, NDK 28.2, MultiDex)
│   ├── assets/models/                 # Bundled offline models (tracked via Git LFS for *.onnx)
│   │   ├── base-encoder.int8.onnx     # Whisper Base encoder (~29 MB)
│   │   ├── base-decoder.int8.onnx     # Whisper Base decoder (~130 MB)
│   │   ├── base-tokens.txt            # Whisper multilingual token vocabulary
│   │   └── silero_vad.onnx            # Silero VAD speech segmentation model (~644 KB)
│   ├── lib/
│   │   └── main.dart                  # Full app: BLE/Wi-Fi streaming, FIFO queue, Silero VAD, Whisper, UI
│   ├── pubspec.yaml                   # Dependencies (sherpa_onnx, path_provider, flutter_blue_plus, etc.)
│   ├── analysis_options.yaml
│   └── README.md
├── .gitattributes                     # Git LFS rules (*.onnx)
├── .gitignore
└── README.md
```

---

## ⚡ System Architecture & Audio Pipeline

```text
 [ESP32 / ESP32-C3 + Mic]
   ├── Wi-Fi SoftAP ("VoiceBox", ws://192.168.4.1:81) ── 640B (320 samples) 16kHz PCM ──┐
   └── BLE Server ("VoiceBox-CTRL") ─────────────────── 2x 320B PCM + START/STOP/STATUS ──┤
                                                                                          ▼
 [Flutter App]
   Int16 LE PCM ──> Float32 [-1.0, 1.0] ──> FIFO Queue ──> Silero VAD (16kHz) ──> Whisper Base ──> UI
```

### How Real-Time Transcription Works
1. **Audio Capture (ESP32):** Samples audio at **16 kHz, 16-bit signed mono PCM** in 20 ms frames (`320` samples = `640` bytes).
2. **PCM Normalization:** Incoming `Uint8List` bytes are converted to `Float32List` (`sample / 32768.0`), while RMS energy is computed for the live **MIC LEVEL** meter.
3. **Voice Activity Detection (`Silero VAD`):** Chunks are queued in a sequential FIFO queue (`_audioQueue`) and fed to `VoiceActivityDetector` (`threshold: 0.35`, `minSpeechDuration: 0.2s`, `minSilenceDuration: 0.4s`, `maxSpeechDuration: 8.0s`).
4. **Offline Speech Recognition (`Whisper Base`):** When VAD emits a complete speech segment, `OfflineRecognizer` (`OfflineWhisperModelConfig`) decodes it locally on-device and displays the full sentence in the **Transcriptions** list.
5. **Clean Stop Flush:** Tapping **STOP STREAMING / RECORDING** sends `STOP` to the ESP32, waits for queued audio, calls `vad.flush()`, and decodes any remaining trailing speech so no spoken words are cut off.

---

## 🔌 Hardware & Firmware (`esp32_firmware/`)

### Option A: INMP441 I2S Digital Mic (`voicebox_esp32_inmp441.ino`) — Recommended
`voicebox_esp32_inmp441.ino` automatically selects I2S pins based on the target board (`CONFIG_IDF_TARGET_ESP32C3`):

| INMP441 Pin | Classic ESP32 (`ESP32 Dev Module`) | ESP32-C3 Super Mini (`ESP32C3 Dev Module`) |
| :--- | :--- | :--- |
| `WS` (LRCLK) | `GPIO 25` | `GPIO 4` |
| `SCK` (BCLK) | `GPIO 32` | `GPIO 5` |
| `SD` (DOUT) | `GPIO 33` | `GPIO 6` |
| `L/R` | `GND` (Left Channel) | `GND` (Left Channel) |
| `VDD` | `3.3V` | `3.3V` |
| `GND` | `GND` | `GND` |

### Option B: Analog Mic (`voicebox_esp32_c3.ino`)
- **Board:** `ESP32C3 Dev Module`
- **Connections:** `OUT` → `GPIO 0` (`ADC1_CH0`), `VCC` → `3.3V`, `GND` → `GND`

### Transport Protocol Specification
- **Wi-Fi SoftAP + WebSocket:**
  - **SSID:** `VoiceBox` | **Password:** `voice1234`
  - **WebSocket:** `ws://192.168.4.1:81/` (binary frames of 640 bytes; supports text commands `START`, `STOP`)
- **Bluetooth Low Energy (BLE):**
  - **Device Name:** `VoiceBox-CTRL`
  - **Service UUID:** `12345678-1234-1234-1234-123456789000`
  - **Command Char (Write):** `12345678-1234-1234-1234-123456789001` (`START`, `STOP`, `STATUS`)
  - **Status Char (Read/Notify):** `12345678-1234-1234-1234-123456789002`
  - **Audio Data Char (Notify):** `12345678-1234-1234-1234-123456789003` (two 320-byte notifications per 640-byte frame)

---

## 📱 Flutter Companion App (`voice_assistant/`)

### Key Features
- **100% Offline AI:** Bundles `base-encoder.int8.onnx`, `base-decoder.int8.onnx`, `base-tokens.txt`, and `silero_vad.onnx` in app assets and copies them to `getApplicationSupportDirectory()/sherpa_models` on startup.
- **3-Mode Language Switcher (Top-Right Translate Icon):**
  - **Auto (Bangla & English):** `language: ""` — auto-detects and transcribes both Bangla and English.
  - **English (Whisper):** `language: "en"`.
  - **Bangla (Whisper):** `language: "bn"` — outputs Bangla Unicode script.
- **Pre-Flight Socket Diagnostics & Presets:** Verifies TCP reachability (`Socket.connect`) before opening the WebSocket, with quick presets for `192.168.4.1:81` (ESP32 AP) and LAN router IPs.
- **Live Status & VU Meter:** Shows real-time mic RMS level, transport badges (`Wi-Fi Socket`, `Bluetooth`, `Whisper AI`), and 1-tap copy transcript cards.

---

## 🛠️ Build & Setup Guide

### 1. Clone with Git LFS
Because the Whisper ONNX models are stored with Git LFS, ensure Git LFS is installed before cloning/pulling:
```bash
git lfs install
git clone https://github.com/Ifty3/voice-assistent.git
cd voice-assistent
git lfs pull
```

### 2. Flash ESP32 Firmware (Arduino IDE)
1. Install required libraries in Arduino IDE: `WebSockets` (by Markus Sattler), `WiFi`, `BLEDevice`.
2. Open `esp32_firmware/voicebox_esp32_inmp441.ino` (for INMP441) or `esp32_firmware/voicebox_esp32_c3.ino` (for analog mic).
3. Select your board (`ESP32 Dev Module` or `ESP32C3 Dev Module`) and click **Upload**.

### 3. Build Flutter Release APK
```bash
cd voice_assistant
flutter pub get
flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
```
The generated APK will be at:
`voice_assistant/build/app/outputs/flutter-apk/app-release.apk`

---

## 🔧 Troubleshooting
- **Wi-Fi connects to `VoiceBox` but WebSocket fails:** Turn off Mobile Data (LTE/5G) on your Android phone and choose **Stay Connected** on the "No Internet Access" prompt so Android routes socket traffic to `192.168.4.1`.
- **BLE audio choppy or noisy:** Prefer **Wi-Fi Socket** mode for full 640-byte WebSocket frames without BLE MTU fragmentation.
- **Gradle NDK / SDK build issues on Windows:** Ensure Android NDK `28.2.13676358` is installed in Android Studio SDK Manager (`android/build.gradle` pins all subprojects to `28.2.13676358`).
