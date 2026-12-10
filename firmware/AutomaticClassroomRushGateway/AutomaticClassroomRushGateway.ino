/*
  Automatic Classroom Rush Gateway
  Receives classroom data over ESP-NOW and forwards it to the web API.

  Required libraries:
    - ArduinoJson 7
  Board: ESP32 Dev Module, ESP32 Arduino core 3.x
  Copy secrets.example.h to secrets.h and configure it before uploading.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "secrets.h"

#define ESPNOW_WIFI_CHANNEL 1
#define DEVICE_ID "airsense-001"

const uint32_t HTTP_TIMEOUT_MS = 8000;
const uint32_t WIFI_RETRY_MS = 10000;
const uint32_t CLASSROOM_ONLINE_MS = 15000;
const uint32_t DEFAULT_POLL_MS = 15000;
const uint32_t COMMAND_RETRY_MS = 5000;

typedef struct struct_message {
  int msgType;
  bool pirDetected;
  int ldrLeft;
  float tempIn;
  bool leftSensorError;
  bool acIsOnByIR;
  int irMode;
  int targetAcTemp;
  bool systemOff;
  bool emergencyMode;
  bool applyTarget;
  uint64_t commandId;
  bool applyLights;
  bool lightLeft;
  bool lightRight;
  bool rightBoardOnline;
  float tempOut;
  int ldrRight;
  bool rightSensorError;
  bool rfidError;
  bool roomLightLeft;
  bool roomLightRight;
  bool roomOccupiedConfirmed;
  uint32_t activeSec;
  uint32_t idleSec;
  int servoLeftAngle;
  int servoRightAngle;
  int recommendedAcTemp;
  bool forgottenAc;
  bool forgottenLight;
  bool ledYellow;
  bool ledBlue;
  bool ledGreen;
} struct_message;

WiFiClientSecure tlsClient;
portMUX_TYPE classroomMux = portMUX_INITIALIZER_UNLOCKED;
struct_message classroomData = {};
uint8_t classroomMac[6] = {};
bool classroomDataReceived = false;
uint32_t classroomLastReceivedAt = 0;
uint32_t pollIntervalMs = DEFAULT_POLL_MS;
uint32_t lastPostAt = 0;
uint32_t lastWifiAttemptAt = 0;
uint64_t lastAttemptedCommandId = 0;
uint32_t lastCommandAttemptAt = 0;
int lastHttpCode = 0;

void onClassroomDataRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (info == nullptr || data == nullptr || len != sizeof(struct_message)) return;

  struct_message received;
  memcpy(&received, data, sizeof(received));
  if (received.msgType != 1) return;
  if (received.ldrLeft < 0 || received.ldrLeft > 4095) return;
  if (!isfinite(received.tempIn) || received.tempIn < -40 || received.tempIn > 80) return;
  if (received.irMode < 0 || received.irMode > 3) return;

  portENTER_CRITICAL(&classroomMux);
  classroomData = received;
  memcpy(classroomMac, info->src_addr, sizeof(classroomMac));
  classroomDataReceived = true;
  classroomLastReceivedAt = millis();
  portEXIT_CRITICAL(&classroomMux);
}

void ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  if (lastWifiAttemptAt != 0 && millis() - lastWifiAttemptAt < WIFI_RETRY_MS) return;

  lastWifiAttemptAt = millis();
  Serial.println("[WiFi] Connecting...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

bool addClassroomPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return true;

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, sizeof(peer.peer_addr));
  peer.channel = ESPNOW_WIFI_CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  const esp_err_t result = esp_now_add_peer(&peer);
  if (result != ESP_OK) {
    Serial.printf("[ESP-NOW] Add classroom peer failed: %d\n", result);
    return false;
  }
  return true;
}

void sendClassroomCommand(JsonObjectConst command, const uint8_t* mac, uint64_t ackCommandId) {
  const char* id = command["id"] | "";
  const uint64_t commandId = strtoull(id, nullptr, 16);
  if (commandId == 0 || commandId == ackCommandId) return;

  const uint32_t now = millis();
  if (commandId == lastAttemptedCommandId &&
      now - lastCommandAttemptAt < COMMAND_RETRY_MS) return;
  if (!addClassroomPeer(mac)) return;

  struct_message outgoing = {};
  outgoing.msgType = 2;
  outgoing.systemOff = command["systemOff"] | false;
  outgoing.emergencyMode = command["emergencyMode"] | false;
  outgoing.applyTarget = command["applyTarget"] | false;
  outgoing.targetAcTemp = command["targetAcTemp"] | 25;
  outgoing.irMode = command["irMode"] | 0;
  outgoing.applyLights = command["applyLights"] | false;
  outgoing.lightLeft = command["lightLeft"] | false;
  outgoing.lightRight = command["lightRight"] | false;
  outgoing.commandId = commandId;

  const esp_err_t result = esp_now_send(mac, (const uint8_t*)&outgoing, sizeof(outgoing));
  if (result != ESP_OK) {
    Serial.printf("[ESP-NOW] Command send failed: %d\n", result);
    return;
  }

  lastAttemptedCommandId = commandId;
  lastCommandAttemptAt = now;
  Serial.printf("[ESP-NOW] Sent classroom command %s\n", id);
}

void postTelemetry() {
  struct_message snapshot;
  uint8_t macSnapshot[6];
  bool hasClassroom;
  bool classroomOnline;

  portENTER_CRITICAL(&classroomMux);
  snapshot = classroomData;
  memcpy(macSnapshot, classroomMac, sizeof(macSnapshot));
  hasClassroom = classroomDataReceived;
  classroomOnline = hasClassroom &&
                    millis() - classroomLastReceivedAt < CLASSROOM_ONLINE_MS;
  portEXIT_CRITICAL(&classroomMux);

  JsonDocument body;
  body["device_id"] = DEVICE_ID;
  body["pm1"] = 0;
  body["pm25"] = 0;
  body["pm10"] = 0;
  body["fanSpeed"] = 0;
  body["light"] = false;
  body["valid"] = false;
  body["commandId"] = "";
  body["rssi"] = WiFi.RSSI();
  body["uptime"] = millis() / 1000;

  JsonObject classroom = body["classroom"].to<JsonObject>();
  classroom["online"] = classroomOnline;
  classroom["tempIn"] = hasClassroom ? snapshot.tempIn : 25.0f;
  classroom["ldrLeft"] = hasClassroom ? snapshot.ldrLeft : 0;
  classroom["pirDetected"] = hasClassroom && snapshot.pirDetected;
  classroom["sensorError"] = !hasClassroom || snapshot.leftSensorError;
  classroom["acIsOn"] = hasClassroom && snapshot.acIsOnByIR;
  classroom["systemOff"] = hasClassroom && snapshot.systemOff;
  classroom["emergencyMode"] = hasClassroom && snapshot.emergencyMode;
  classroom["irMode"] = hasClassroom ? snapshot.irMode : 0;

  char ackId[17];
  snprintf(ackId, sizeof(ackId), "%016llx", (unsigned long long)snapshot.commandId);
  classroom["ackCommandId"] = snapshot.commandId == 0 ? "" : ackId;

  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(tlsClient, String(API_BASE) + "/api/device/telemetry")) {
    Serial.println("[HTTP] begin failed");
    lastHttpCode = -1;
    return;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + DEVICE_TOKEN);

  String payload;
  serializeJson(body, payload);
  lastHttpCode = http.POST(payload);
  if (lastHttpCode != 200) {
    Serial.printf("[HTTP] Telemetry failed: %d\n", lastHttpCode);
    const String response = http.getString();
    if (response.length() > 0) Serial.println(response);
    http.end();
    return;
  }

  String response = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, response)) {
    Serial.println("[HTTP] Invalid JSON response");
    return;
  }

  pollIntervalMs = constrain(
    doc["nextPollMs"] | DEFAULT_POLL_MS,
    (uint32_t)2000,
    (uint32_t)60000
  );

  JsonObjectConst command = doc["classroomCommand"].as<JsonObjectConst>();
  if (!command.isNull() && hasClassroom && classroomOnline) {
    sendClassroomCommand(command, macSnapshot, snapshot.commandId);
  }

  Serial.printf("[HTTP] Telemetry OK | classroom %s\n",
                classroomOnline ? "ONLINE" : "OFFLINE");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Automatic Classroom Rush Gateway ===");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (esp_wifi_set_channel(ESPNOW_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
    Serial.println("[ESP-NOW] Failed to set Wi-Fi channel");
    return;
  }
  const esp_err_t nowResult = esp_now_init();
  if (nowResult != ESP_OK) {
    Serial.printf("[ESP-NOW] Init failed: %d\n", nowResult);
    return;
  }
  esp_now_register_recv_cb(onClassroomDataRecv);
  Serial.println("[ESP-NOW] Waiting for classroom board broadcasts");

  tlsClient.setCACert(ROOT_CA);
  ensureWifi();
}

void loop() {
  ensureWifi();

  if (WiFi.status() == WL_CONNECTED) {
    static bool reportedNetwork = false;
    if (!reportedNetwork) {
      uint8_t channel = 0;
      wifi_second_chan_t secondChannel;
      esp_wifi_get_channel(&channel, &secondChannel);
      Serial.printf("[WiFi] Connected | IP: %s | channel: %u\n",
                    WiFi.localIP().toString().c_str(), channel);
      if (channel != ESPNOW_WIFI_CHANNEL) {
        Serial.printf("[WARNING] Set router 2.4 GHz channel to %u to match classroom boards\n",
                      ESPNOW_WIFI_CHANNEL);
      }
      reportedNetwork = true;
    }

    if (millis() - lastPostAt >= pollIntervalMs) {
      lastPostAt = millis();
      postTelemetry();
    }
  }

  delay(10);
}
