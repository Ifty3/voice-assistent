/*
 * VoiceBox Dual-Transport Firmware (ESP32 DevKit V1 + INMP441 + Button + LED)
 * Supports:
 *   1. Wi-Fi WebSocket Streaming (ws://192.168.4.1:81/)
 *   2. Bluetooth Low Energy (BLE) Streaming & Control ("VoiceBox")
 *   3. Physical Hold-to-Record Button (GPIO 4) + Status LED (GPIO 2)
 */

#include <WiFi.h>
#include <WebSocketsServer.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "esp_timer.h"
#include <driver/i2s.h>

// ========================================
// INMP441 I2S PINS
// ========================================
#define I2S_WS   25
#define I2S_SCK  32
#define I2S_SD   33

// BUTTON + LED
#define BUTTON_PIN 4
#define LED_PIN    2

#define SAMPLE_RATE 16000
#define FRAME_SIZE 320 // 320 samples @ 16-bit = 640 bytes (20ms)

#define I2S_PORT I2S_NUM_0

// INMP441 32-bit raw samples
int32_t i2sBuffer[FRAME_SIZE];

// Output 16-bit PCM
int16_t pcmBuffer[FRAME_SIZE];

// ========================================
// WIFI CONFIGURATION
// ========================================
const char* WIFI_NAME = "VoiceBox";
const char* WIFI_PASS = "voice1234";

// ========================================
// BLE UUID DEFINITIONS
// ========================================
#define SERVICE_UUID        "12345678-1234-1234-1234-123456789000"
#define COMMAND_UUID        "12345678-1234-1234-1234-123456789001"
#define STATUS_UUID         "12345678-1234-1234-1234-123456789002"
#define AUDIO_DATA_UUID     "12345678-1234-1234-1234-123456789003"

// ========================================
// GLOBAL OBJECTS
// ========================================
WebSocketsServer webSocket(81);

BLECharacteristic* statusCharacteristic = nullptr;
BLECharacteristic* audioCharacteristic = nullptr;

volatile bool micEnabled = false;
volatile bool remoteMicEnabled = false;
volatile bool bleConnected = false;
volatile bool audioClient = false;

// ========================================
// BLE SERVER CALLBACKS
// ========================================
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* server) override {
    bleConnected = true;
    Serial.println("[BLE] Client Connected");
  }

  void onDisconnect(BLEServer* server) override {
    bleConnected = false;
    Serial.println("[BLE] Client Disconnected");
    BLEDevice::startAdvertising();
  }
};

// ========================================
// BLE COMMAND CALLBACKS
// ========================================
class CommandCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    String command = String(characteristic->getValue().c_str());
    command.trim();

    if (command == "START") {
      remoteMicEnabled = true;
      Serial.println("[BLE CMD] START");
    } else if (command == "STOP") {
      remoteMicEnabled = false;
      Serial.println("[BLE CMD] STOP");
    } else if (command == "STATUS") {
      if (statusCharacteristic != nullptr) {
        statusCharacteristic->setValue(micEnabled ? "RECORDING" : "IDLE");
        statusCharacteristic->notify();
      }
    }
  }
};

// ========================================
// I2S MICROPHONE INITIALIZATION
// ========================================
bool setupMicrophone() {
  Serial.println("[MIC] Initializing INMP441...");

  i2s_config_t config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    // L/R connected to GND = LEFT CHANNEL
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pins = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  esp_err_t result = i2s_driver_install(I2S_PORT, &config, 0, NULL);
  if (result != ESP_OK) {
    Serial.print("[MIC] Driver Install Failed: ");
    Serial.println(esp_err_to_name(result));
    return false;
  }

  result = i2s_set_pin(I2S_PORT, &pins);
  if (result != ESP_OK) {
    Serial.print("[MIC] Pin Configuration Failed: ");
    Serial.println(esp_err_to_name(result));
    return false;
  }

  i2s_zero_dma_buffer(I2S_PORT);

  Serial.println("[MIC] INMP441 Initialized Successfully");
  Serial.println("[MIC] Sample Rate: 16000 Hz | Channel: LEFT | PCM: 16-bit");
  return true;
}

// ========================================
// BLE SETUP
// ========================================
void setupBLE() {
  BLEDevice::init("VoiceBox");

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());

  BLEService* service = server->createService(SERVICE_UUID);

  // Command Characteristic
  BLECharacteristic* commandCharacteristic = service->createCharacteristic(
    COMMAND_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  commandCharacteristic->setCallbacks(new CommandCallbacks());

  // Status Characteristic
  statusCharacteristic = service->createCharacteristic(
    STATUS_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  statusCharacteristic->addDescriptor(new BLE2902());
  statusCharacteristic->setValue("READY");

  // Audio Characteristic
  audioCharacteristic = service->createCharacteristic(
    AUDIO_DATA_UUID,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  audioCharacteristic->addDescriptor(new BLE2902());

  service->start();

  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  BLEDevice::startAdvertising();

  Serial.println("[BLE] Advertising Started");
}

// ========================================
// WIFI SETUP
// ========================================
void setupWiFi() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAME, WIFI_PASS, 1, false, 4);

  Serial.print("[WiFi] SoftAP IP: ");
  Serial.println(WiFi.softAPIP());

  webSocket.begin();
  Serial.println("[WebSocket] Started on port 81");
}

// ========================================
// WEBSOCKET EVENT HANDLER
// ========================================
void webSocketEvent(uint8_t number, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    audioClient = true;
    Serial.println("[WiFi WS] Audio Client Connected");
    webSocket.sendTXT(number, "READY");
  } else if (type == WStype_DISCONNECTED) {
    audioClient = false;
    Serial.println("[WiFi WS] Audio Client Disconnected");
  } else if (type == WStype_TEXT) {
    String cmd;
    for (size_t i = 0; i < length; i++) {
      cmd += (char)payload[i];
    }
    cmd.trim();

    if (cmd == "START") {
      remoteMicEnabled = true;
      Serial.println("[WiFi CMD] START");
    } else if (cmd == "STOP") {
      remoteMicEnabled = false;
      Serial.println("[WiFi CMD] STOP");
    }
  }
}

void notifyStatus(const char* statusText) {
  if (audioClient) {
    webSocket.broadcastTXT(statusText);
  }
  if (bleConnected && statusCharacteristic != nullptr) {
    statusCharacteristic->setValue(statusText);
    statusCharacteristic->notify();
  }
}

// ========================================
// I2S AUDIO CAPTURE
// ========================================
bool captureAudioFrame() {
  size_t bytesRead = 0;
  esp_err_t result = i2s_read(
    I2S_PORT,
    i2sBuffer,
    sizeof(i2sBuffer),
    &bytesRead,
    portMAX_DELAY
  );

  if (result != ESP_OK) {
    return false;
  }

  int count = bytesRead / sizeof(int32_t);
  if (count != FRAME_SIZE) {
    return false;
  }

  // Convert INMP441 32-bit I2S data to signed 16-bit PCM
  for (int i = 0; i < FRAME_SIZE; i++) {
    int32_t sample = i2sBuffer[i] >> 14;
    if (sample > 32767) sample = 32767;
    if (sample < -32768) sample = -32768;
    pcmBuffer[i] = (int16_t)sample;
  }

  return true;
}

// ========================================
// AUDIO BROADCAST
// ========================================
void sendAudioFrame() {
  if (!captureAudioFrame()) {
    return;
  }

  // 1. Wi-Fi WebSocket (Raw 640-byte PCM frame)
  if (audioClient) {
    webSocket.broadcastBIN((uint8_t*)pcmBuffer, sizeof(pcmBuffer));
  }

  // 2. Bluetooth BLE (Two 320-byte notifications = 640 bytes total)
  if (bleConnected && audioCharacteristic != nullptr) {
    audioCharacteristic->setValue((uint8_t*)pcmBuffer, 320);
    audioCharacteristic->notify();

    audioCharacteristic->setValue((uint8_t*)pcmBuffer + 320, 320);
    audioCharacteristic->notify();
  }

  webSocket.loop();
}

// ========================================
// SETUP
// ========================================
void setup() {
  Serial.begin(115200);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  delay(1000);

  Serial.println();
  Serial.println("================================");
  Serial.println("VOICEBOX INMP441 FIRMWARE");
  Serial.println("ESP32 DEVKIT V1 + INMP441 + BUTTON");
  Serial.println("================================");

  if (!setupMicrophone()) {
    Serial.println("[ERROR] Microphone Initialization Failed");
    while (true) {
      delay(1000);
    }
  }

  setupWiFi();
  webSocket.onEvent(webSocketEvent);
  setupBLE();

  Serial.println();
  Serial.println("VOICEBOX (DUAL-TRANSPORT) READY");
  Serial.println("[MIC] INMP441 ACTIVE | 16kHz / 16-bit / PCM");
  Serial.println("[WIFI] READY | [BLE] READY");
  Serial.println("[BUTTON] Hold GPIO4 button to record");
  Serial.println("[LED] GPIO2 follows recording state");
  Serial.println("[WIFI NAME] VoiceBox | [BLE NAME] VoiceBox");
  Serial.println("[CONTROL] Physical button + START / STOP / STATUS");
  Serial.println("================================");
}

// ========================================
// MAIN LOOP
// ========================================
void loop() {
  webSocket.loop();

  // Physical button is active LOW because INPUT_PULLUP is used.
  // Hold the button to turn on the LED and stream microphone audio.
  static bool lastButtonState = HIGH;
  static uint32_t lastDebounceTime = 0;
  static bool stableButtonState = HIGH;
  static bool prevButtonPressed = false;

  bool reading = digitalRead(BUTTON_PIN);
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
    lastButtonState = reading;
  }

  if (millis() - lastDebounceTime > 35) {
    stableButtonState = reading;
  }

  bool buttonPressed = (stableButtonState == LOW);

  if (buttonPressed != prevButtonPressed) {
    prevButtonPressed = buttonPressed;
    if (buttonPressed) {
      Serial.println("[BTN] Pressed -> BTN_START");
      notifyStatus("BTN_START");
    } else if (!remoteMicEnabled) {
      Serial.println("[BTN] Released -> BTN_STOP");
      notifyStatus("BTN_STOP");
    }
  }

  // Button press OR a START command enables recording.
  micEnabled = buttonPressed || remoteMicEnabled;

  // LED stays ON exactly while recording is enabled.
  digitalWrite(LED_PIN, micEnabled ? HIGH : LOW);

  // Stream audio only while recording and a client is connected.
  if (micEnabled && (audioClient || bleConnected)) {
    sendAudioFrame();
  } else {
    delay(1);
  }
}
