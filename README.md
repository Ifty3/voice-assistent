# VoiceBox — Offline Edge AI Voice Assistant (ESP32 + Flutter + Whisper Small)

An end-to-end **100% offline edge AI voice assistant** ecosystem combining an **ESP32 / ESP32-C3** IoT microphone node (**INMP441 I2S Digital Mic** or Analog ADC Mic) with a **Flutter** companion app powered by **Sherpa-ONNX Whisper Small** (`whisper-small` int8) and **Silero VAD** for real-time **Bangla & English** speech-to-text transcription.

---

## 📁 Complete Repository Structure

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

## 🛠️ Setup, Flashing & Build Guide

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

### 3. Verify & Build Flutter Companion App
```bash
cd voice_assistant
flutter pub get
flutter analyze
flutter build apk --release --no-tree-shake-icons --android-skip-build-dependency-validation
```
Generated APK location:
`voice_assistant/build/app/outputs/flutter-apk/app-release.apk`

---

## 🔧 Troubleshooting
- **Wi-Fi connects to `VoiceBox` but WebSocket fails:** Turn OFF Mobile Data (LTE/5G) on Android and tap **Stay Connected** on the "No Internet Access" prompt so socket traffic routes to `192.168.4.1`.
- **BLE audio choppy or packets dropped:** Prefer **Wi-Fi Socket** mode (`Connect Wi-Fi`) for full 640-byte WebSocket frames without BLE MTU fragmentation.
- **Gradle NDK build issues on Windows:** Ensure Android NDK `28.2.13676358` is installed in Android Studio SDK Manager (`voice_assistant/android/build.gradle` pins all subprojects to `28.2.13676358`).
