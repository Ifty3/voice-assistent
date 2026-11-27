# Voice Assistant (ESP32 Firmware + Flutter App)

An end-to-end edge AI offline voice assistant ecosystem featuring **ESP32 / ESP32-C3** IoT microphone nodes (Analog ADC or **INMP441 I2S**) and a cross-platform **Flutter** companion app powered by **Sherpa-ONNX Whisper Base** + **Silero VAD** for real-time **Bangla & English** transcription.

---

## 📁 Repository Structure

```text
.
├── esp32_firmware/
│   ├── voicebox_esp32_c3.ino          # Dual-transport (BLE & Wi-Fi WebSocket) ADC mic firmware for ESP32-C3
│   └── voicebox_esp32_inmp441.ino     # Dual-transport INMP441 I2S digital mic firmware (ESP32 & ESP32-C3)
├── voice_assistant/                   # Flutter Application
│   ├── android/                       # Native Android setup (Gradle 8.7, AGP 8.6, NDK 28.2, MultiDex)
│   ├── assets/models/                 # Bundled Whisper Base (int8 ONNX) + Silero VAD models (Git LFS)
│   │   ├── base-encoder.int8.onnx
│   │   ├── base-decoder.int8.onnx
│   │   ├── base-tokens.txt
│   │   └── silero_vad.onnx
│   ├── lib/
│   │   └── main.dart                  # Flutter app UI & logic (BLE, WebSocket, Silero VAD, Whisper)
│   ├── pubspec.yaml                   # Flutter dependencies (sherpa_onnx, path_provider, flutter_blue_plus, etc.)
│   ├── analysis_options.yaml
│   └── README.md
├── .gitattributes                     # Git LFS tracking for *.onnx models
├── .gitignore
└── README.md
```

---

## ⚡ System Architecture & Components

```text
 [ESP32 / ESP32-C3 Node + Mic]
   ├── BLE Server ("VoiceBox-CTRL") ─── Command State & Control + 320B PCM ──> [Flutter App]
   └── Wi-Fi AP ("VoiceBox", ws://:81) ─ Raw 16kHz PCM Audio (640B) ─────────> [Silero VAD] ──> [Whisper Base] ──> [UI]
```

### 1. ESP32 Firmware (`esp32_firmware/`)
- **Analog Mic (`voicebox_esp32_c3.ino`):** ESP32-C3 Super Mini, `GPIO 0` (`ADC1_CH0`).
- **INMP441 I2S Digital Mic (`voicebox_esp32_inmp441.ino`):**
  - Auto-selects pins by target board:
    - **ESP32 Dev Module:** `WS=25`, `SCK=32`, `SD=33`
    - **ESP32-C3 Super Mini:** `WS=4`, `SCK=5`, `SD=6`
- **Dual Transport:**
  - **Wi-Fi WebSocket Server:** Port `81` (`ws://192.168.4.1:81/`). SoftAP SSID: `VoiceBox`, Password: `voice1234`. Transmits raw `16kHz 16-bit mono PCM` frames (`640 bytes` / `20ms`).
  - **Bluetooth Low Energy (BLE):** Advertised name `VoiceBox-CTRL`. Supports `START` / `STOP` / `STATUS` commands and streams two `320-byte` PCM notifications per frame.

### 2. Flutter Companion App (`voice_assistant/`)
- **Sherpa-ONNX Whisper Base (`whisper-base` int8) + Silero VAD:**
  - Bundled offline models (`base-encoder.int8.onnx`, `base-decoder.int8.onnx`, `base-tokens.txt`, `silero_vad.onnx`) copied to app support storage on startup.
  - Converts incoming 16-bit LE PCM bytes to `Float32List` (`sample / 32768.0`), queues chunks in a FIFO buffer, segments speech via `VoiceActivityDetector` (16kHz), and decodes via `OfflineRecognizer`.
  - Flushes remaining audio (`vad.flush()`) when stopping streaming so trailing words are not lost.
- **Language Selector (Top-Right Translate Icon):**
  - **Auto (Bangla & English):** `language: ""` (auto-detects both Bangla and English).
  - **English (Whisper):** `language: "en"`.
  - **Bangla (Whisper):** `language: "bn"` (outputs Bangla Unicode text).
- **Pre-flight Socket Diagnostics & Network Presets:** Tests TCP connectivity (`Socket.connect`) before WebSocket handshake, with modal presets for `192.168.4.1:81` or custom LAN IPs.

---

## 🛠️ Setup Guide

### 1. Flashing Firmware (Arduino IDE)
- For **INMP441 I2S mic**, open `esp32_firmware/voicebox_esp32_inmp441.ino` and select either `ESP32 Dev Module` or `ESP32C3 Dev Module`.
- For **Analog mic (ESP32-C3)**, open `esp32_firmware/voicebox_esp32_c3.ino` and select `ESP32C3 Dev Module`.
- Required libraries: `WebSockets` (Markus Sattler), `WiFi`, `BLEDevice`.

### 2. Mobile App Setup (Flutter)
1. Ensure Git LFS files are pulled (`git lfs pull`), then navigate to the app directory:
   ```bash
   cd voice_assistant
   flutter pub get
   ```
2. Build the Release APK:
   ```bash
   flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
   ```
   Output APK: `voice_assistant/build/app/outputs/flutter-apk/app-release.apk`
