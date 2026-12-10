/*
  AirSense — PMS5003 + ESP32 + OLED + PWM fan module + light
  ส่ง telemetry ไป Next.js API และรับคำสั่งความเร็วพัดลม/ไฟกลับมาใน response เดียวกัน

  Libraries (Arduino Library Manager):
    - Adafruit PM25 AQI Sensor
    - Adafruit GFX Library
    - Adafruit SSD1306
    - ArduinoJson (v7)
  Board: ESP32 Dev Module (ESP32 Arduino core 2.x หรือ 3.x)

  ตั้งค่า: คัดลอก secrets.example.h เป็น secrets.h แล้วแก้ค่า
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_arduino_version.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_PM25AQI.h>
#include <ArduinoJson.h>

#include "secrets.h"

// ---------------- Pin mapping ----------------
#define PMS_RX 16          // ESP32 RX2  <- PMS5003 TX
#define PMS_TX 17          // ESP32 TX2  -> PMS5003 RX
#define OLED_SDA 21
#define OLED_SCL 22
#define FAN_PWM_PIN 4
#define LIGHT_PIN 18
#define LIGHT_ACTIVE_LOW false   // ตั้งเป็น true ถ้าโมดูลไฟทำงานเมื่อ GPIO เป็น LOW
#define FAN_PWM_CHANNEL 0
#define FAN_PWM_FREQ_HZ 25000
#define FAN_PWM_RESOLUTION 8

// ---------------- Settings ----------------
const char* DEVICE_ID = "airsense-001";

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
} struct_message;


const uint32_t SENSOR_READ_MS      = 1000;
const uint32_t SENSOR_STALE_MS     = 5000;    // ไม่ได้ค่าใหม่เกินนี้ = valid:false
const uint32_t DEFAULT_POLL_MS     = 5000;    // ใช้จนกว่า Server จะบอก nextPollMs
const uint32_t MIN_POLL_MS         = 1000;
const uint32_t MAX_POLL_MS         = 60000;
const uint32_t HTTP_TIMEOUT_MS     = 8000;
const uint32_t WIFI_RETRY_MS       = 10000;
const uint32_t CLASSROOM_ONLINE_MS = 15000;

// Fail-safe: ถ้าติดต่อ Server ไม่ได้นานเกินนี้ ให้ปิดพัดลมเอง (0 = ปิดฟีเจอร์นี้)
const uint32_t FAILSAFE_OFF_AFTER_MS = 30UL * 60UL * 1000UL;

// ---------------- Globals ----------------
Adafruit_SSD1306 display(128, 64, &Wire, -1);
Adafruit_PM25AQI aqi;
WiFiClientSecure tlsClient;

bool oledOk = false;
bool pmsOk = false;

uint16_t pm1 = 0, pm25 = 0, pm10 = 0;
uint32_t lastPmsReadOk = 0;
uint32_t lastSensorAttempt = 0;

int fanSpeed = 0;
bool lightState = false;
bool fanPwmReady = false;
String lastCommandId = "";

uint32_t pollIntervalMs = DEFAULT_POLL_MS;
uint32_t lastPost = 0;
bool sendNow = true;
uint32_t lastServerOk = 0;
int lastHttpCode = 0;
uint32_t lastWifiAttempt = 0;

portMUX_TYPE classroomMux = portMUX_INITIALIZER_UNLOCKED;
struct_message classroomData = {};
uint8_t classroomMac[6] = {};
bool classroomDataReceived = false;
uint32_t classroomLastReceivedAt = 0;

// ---------------- Helpers ----------------
void setFanSpeed(int speed) {
  if (!fanPwmReady) {
    fanSpeed = 0;
    return;
  }
  fanSpeed = constrain(speed, 0, 100);
  const uint32_t duty = (fanSpeed * 255 + 50) / 100;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(FAN_PWM_PIN, duty);
#else
  ledcWrite(FAN_PWM_CHANNEL, duty);
#endif
  Serial.printf("[FAN] %d%% (PWM %lu/255)\n", fanSpeed, (unsigned long)duty);
}

void setupFanPwm() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  fanPwmReady = ledcAttach(FAN_PWM_PIN, FAN_PWM_FREQ_HZ, FAN_PWM_RESOLUTION);
#else
  fanPwmReady = ledcSetup(FAN_PWM_CHANNEL, FAN_PWM_FREQ_HZ, FAN_PWM_RESOLUTION) > 0;
  if (fanPwmReady) ledcAttachPin(FAN_PWM_PIN, FAN_PWM_CHANNEL);
#endif
  if (!fanPwmReady) Serial.println("[FAN] PWM initialization failed");
  setFanSpeed(0);
}

void setLight(bool on) {
  lightState = on;
  digitalWrite(LIGHT_PIN, LIGHT_ACTIVE_LOW ? (on ? HIGH : LOW ) : (on ? LOW : HIGH ));
  Serial.printf("[LIGHT] %s\n", on ? "ON" : "OFF");
}

bool sensorValid() {
  return pmsOk && lastPmsReadOk != 0 && millis() - lastPmsReadOk < SENSOR_STALE_MS;
}

void ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  if (lastWifiAttempt != 0 && millis() - lastWifiAttempt < WIFI_RETRY_MS) return;
  lastWifiAttempt = millis();
  Serial.println("[WiFi] connecting...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void readSensor() {
  if (!pmsOk || millis() - lastSensorAttempt < SENSOR_READ_MS) return;
  lastSensorAttempt = millis();
  PM25_AQI_Data data;
  if (aqi.read(&data)) {
    pm1 = data.pm10_env;    // PM1.0
    pm25 = data.pm25_env;   // PM2.5
    pm10 = data.pm100_env;  // PM10
    lastPmsReadOk = millis();
  }
}

void onClassroomDataRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len != sizeof(struct_message) || info == nullptr) return;
  struct_message received;
  memcpy(&received, data, sizeof(received));
  if (received.msgType != 1) return;

  portENTER_CRITICAL(&classroomMux);
  classroomData = received;
  memcpy(classroomMac, info->src_addr, sizeof(classroomMac));
  classroomDataReceived = true;
  classroomLastReceivedAt = millis();
  portEXIT_CRITICAL(&classroomMux);
}

bool addClassroomPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return true;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, sizeof(peer.peer_addr));
  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  const esp_err_t result = esp_now_add_peer(&peer);
  if (result != ESP_OK) {
    Serial.printf("[ESP-NOW] add peer failed: %d\n", result);
    return false;
  }
  return true;
}

void sendClassroomCommand(JsonObject command, const uint8_t* mac) {
  const char* id = command["id"] | "";
  const uint64_t commandId = strtoull(id, nullptr, 16);
  if (commandId == 0 || !addClassroomPeer(mac)) return;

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
  if (result != ESP_OK) Serial.printf("[ESP-NOW] command send failed: %d\n", result);
}

void drawOled() {
  if (!oledOk) return;
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("AirSense ");
  display.print(WiFi.status() == WL_CONNECTED ? "WiFi" : "noWiFi");
  display.print(lastHttpCode == 200 ? " OK" : " --");

  display.setCursor(0, 14);
  display.print("PM2.5");
  display.setTextSize(3);
  display.setCursor(0, 24);
  if (sensorValid()) display.print(pm25); else display.print("--");

  display.setTextSize(1);
  display.setCursor(80, 24);
  display.print("PM1 ");
  display.print(sensorValid() ? String(pm1) : "--");
  display.setCursor(80, 36);
  display.print("PM10 ");
  display.print(sensorValid() ? String(pm10) : "--");

  display.setCursor(0, 56);
  display.print("FAN:");
  display.print(fanSpeed);
  display.print("% L:");
  display.print(lightState ? "ON" : "OFF");
  display.display();
}

// ส่ง telemetry และรับคำสั่งกลับมา
void postTelemetry() {
  struct_message classroomSnapshot;
  uint8_t classroomMacSnapshot[6];
  bool hasClassroom;
  bool classroomOnline;
  uint64_t classroomAckId;
  portENTER_CRITICAL(&classroomMux);
  classroomSnapshot = classroomData;
  memcpy(classroomMacSnapshot, classroomMac, sizeof(classroomMacSnapshot));
  hasClassroom = classroomDataReceived;
  classroomOnline = hasClassroom && millis() - classroomLastReceivedAt < CLASSROOM_ONLINE_MS;
  classroomAckId = classroomSnapshot.commandId;
  portEXIT_CRITICAL(&classroomMux);

  JsonDocument body;
  body["device_id"] = DEVICE_ID;
  body["pm1"] = pm1;
  body["pm25"] = pm25;
  body["pm10"] = pm10;
  body["fanSpeed"] = fanSpeed;
  body["light"] = lightState;
  body["valid"] = sensorValid();
  body["commandId"] = lastCommandId;
  body["rssi"] = WiFi.RSSI();
  body["uptime"] = millis() / 1000;
  JsonObject classroom = body["classroom"].to<JsonObject>();
  classroom["online"] = classroomOnline;
  classroom["tempIn"] = hasClassroom ? classroomSnapshot.tempIn : 25.0;
  classroom["ldrLeft"] = hasClassroom ? classroomSnapshot.ldrLeft : 0;
  classroom["pirDetected"] = hasClassroom ? classroomSnapshot.pirDetected : false;
  classroom["sensorError"] = !hasClassroom || classroomSnapshot.leftSensorError;
  classroom["acIsOn"] = hasClassroom && classroomSnapshot.acIsOnByIR;
  classroom["systemOff"] = hasClassroom && classroomSnapshot.systemOff;
  classroom["emergencyMode"] = hasClassroom && classroomSnapshot.emergencyMode;
  classroom["irMode"] = hasClassroom ? classroomSnapshot.irMode : 0;
  char ackId[17];
  snprintf(ackId, sizeof(ackId), "%016llx", (unsigned long long)classroomAckId);
  classroom["ackCommandId"] = classroomAckId == 0 ? "" : ackId;
  String payload;
  serializeJson(body, payload);

  HTTPClient http;
  http.setReuse(true);  // keep-alive: ลดเวลา TLS handshake
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(tlsClient, String(API_BASE) + "/api/device/telemetry")) {
    Serial.println("[HTTP] begin failed");
    lastHttpCode = -1;
    return;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + DEVICE_TOKEN);

  int code = http.POST(payload);
  lastHttpCode = code;
  if (code != 200) {
    String responseBody = http.getString();
    Serial.printf("[HTTP] telemetry -> %d %s\n", code, code < 0 ? http.errorToString(code).c_str() : "");
    if (responseBody.length() > 0) {
      Serial.printf("[HTTP] response body: %s\n", responseBody.c_str());
    }
    http.end();
    return;
  }
  String resp = http.getString();
  http.end();
  lastServerOk = millis();

  JsonDocument doc;
  if (deserializeJson(doc, resp)) {
    Serial.println("[HTTP] bad JSON response");
    return;
  }

  uint32_t next = doc["nextPollMs"] | DEFAULT_POLL_MS;
  pollIntervalMs = constrain(next, MIN_POLL_MS, MAX_POLL_MS);

  JsonObject classroomCommand = doc["classroomCommand"].as<JsonObject>();
  if (!classroomCommand.isNull() && hasClassroom) {
    sendClassroomCommand(classroomCommand, classroomMacSnapshot);
  }

  const char* id = doc["command"]["id"];  // null ถ้าไม่มีคำสั่ง
  if (id && lastCommandId != id) {
    int wantFanSpeed = doc["command"]["fanSpeed"] | 0;
    bool wantLight = doc["command"]["light"] | false;
    Serial.printf("[CMD] new %s fan=%d%% light=%d\n", id, wantFanSpeed, wantLight);
    setFanSpeed(wantFanSpeed);
    setLight(wantLight);
    lastCommandId = id;
    sendNow = true;  // ส่ง telemetry ยืนยันทันที ไม่ต้องรอรอบถัดไป
  }
}

void checkFailsafe() {
  if (FAILSAFE_OFF_AFTER_MS == 0 || fanSpeed == 0) return;
  uint32_t since = lastServerOk == 0 ? millis() : millis() - lastServerOk;
  if (since > FAILSAFE_OFF_AFTER_MS) {
    Serial.println("[FAILSAFE] no server contact, setting fan speed to 0");
    setFanSpeed(0);
  }
}

// ---------------- Setup / Loop ----------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nAirSense starting");

  setupFanPwm();
  pinMode(LIGHT_PIN, OUTPUT);
  setLight(false);

  Wire.begin(OLED_SDA, OLED_SCL);
  oledOk = display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (!oledOk) Serial.println("[OLED] not found (ทำงานต่อได้โดยไม่มีจอ)");

  Serial2.setRxBufferSize(1024);  // กันข้อมูลล้นระหว่างรอ HTTP
  Serial2.begin(9600, SERIAL_8N1, PMS_RX, PMS_TX);
  pmsOk = aqi.begin_UART(&Serial2);
  if (!pmsOk) Serial.println("[PMS5003] begin failed");

#if ALLOW_INSECURE_TLS
  Serial.println("[TLS] WARNING: certificate validation DISABLED");
  tlsClient.setInsecure();
#else
  tlsClient.setCACert(ROOT_CA);
#endif

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] init failed");
  } else {
    esp_now_register_recv_cb(onClassroomDataRecv);
    Serial.println("[ESP-NOW] classroom bridge ready");
  }
  ensureWifi();
}

void loop() {
  ensureWifi();
  readSensor();
  drawOled();
  checkFailsafe();

  static bool espNowConfigReported = false;
  if (WiFi.status() == WL_CONNECTED && !espNowConfigReported) {
    uint8_t channel = 0;
    wifi_second_chan_t secondChannel;
    esp_wifi_get_channel(&channel, &secondChannel);
    Serial.printf("[ESP-NOW] Gateway MAC: %s | Wi-Fi channel: %u\n", WiFi.macAddress().c_str(), channel);
    espNowConfigReported = true;
  }

  if (WiFi.status() == WL_CONNECTED &&
      (sendNow || millis() - lastPost >= pollIntervalMs)) {
    sendNow = false;
    lastPost = millis();
    postTelemetry();
  }
  delay(10);
}
