/*
  AirSense — PMS5003 + ESP32 + OLED + Relay
  ส่ง telemetry ไป Next.js API บน Vercel และรับคำสั่งพัดลมกลับมาใน response เดียวกัน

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
#define RELAY_PIN 26
#define RELAY_ACTIVE_LOW false   // เปลี่ยนเป็น false ถ้า Relay ทำงานกลับด้าน

// ---------------- Settings ----------------
const char* DEVICE_ID = "airsense-001";


const uint32_t SENSOR_READ_MS      = 1000;
const uint32_t SENSOR_STALE_MS     = 5000;    // ไม่ได้ค่าใหม่เกินนี้ = valid:false
const uint32_t DEFAULT_POLL_MS     = 5000;    // ใช้จนกว่า Server จะบอก nextPollMs
const uint32_t MIN_POLL_MS         = 1000;
const uint32_t MAX_POLL_MS         = 60000;
const uint32_t HTTP_TIMEOUT_MS     = 8000;
const uint32_t WIFI_RETRY_MS       = 10000;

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

bool fanState = false;
String lastCommandId = "";

uint32_t pollIntervalMs = DEFAULT_POLL_MS;
uint32_t lastPost = 0;
bool sendNow = true;
uint32_t lastServerOk = 0;
int lastHttpCode = 0;
uint32_t lastWifiAttempt = 0;

// ---------------- Helpers ----------------
void setFan(bool on) {
  fanState = on;
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
  Serial.printf("[FAN] %s\n", on ? "ON" : "OFF");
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
  display.print("FAN: ");
  display.print(fanState ? "ON" : "OFF");
  display.display();
}

// ส่ง telemetry และรับคำสั่งกลับมา
void postTelemetry() {
  JsonDocument body;
  body["device_id"] = DEVICE_ID;
  body["pm1"] = pm1;
  body["pm25"] = pm25;
  body["pm10"] = pm10;
  body["fan"] = fanState;
  body["valid"] = sensorValid();
  body["commandId"] = lastCommandId;
  body["rssi"] = WiFi.RSSI();
  body["uptime"] = millis() / 1000;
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
    Serial.printf("[HTTP] telemetry -> %d %s\n", code, code < 0 ? http.errorToString(code).c_str() : "");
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

  const char* id = doc["command"]["id"];  // null ถ้าไม่มีคำสั่ง
  if (id && lastCommandId != id) {
    bool wantFan = doc["command"]["fan"] | false;
    Serial.printf("[CMD] new %s fan=%d\n", id, wantFan);
    setFan(wantFan);
    lastCommandId = id;
    sendNow = true;  // ส่ง telemetry ยืนยันทันที ไม่ต้องรอรอบถัดไป
  }
}

void checkFailsafe() {
  if (FAILSAFE_OFF_AFTER_MS == 0 || !fanState) return;
  uint32_t since = lastServerOk == 0 ? millis() : millis() - lastServerOk;
  if (since > FAILSAFE_OFF_AFTER_MS) {
    Serial.println("[FAILSAFE] no server contact, turning fan OFF");
    setFan(false);
  }
}

// ---------------- Setup / Loop ----------------
void setup() {
  // ตั้ง Relay เป็น OFF ก่อนอย่างอื่น
  pinMode(RELAY_PIN, OUTPUT);
  setFan(false);

  Serial.begin(115200);
  delay(200);
  Serial.println("\nAirSense starting");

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
  ensureWifi();
}

void loop() {
  ensureWifi();
  readSensor();
  drawOled();
  checkFailsafe();

  if (WiFi.status() == WL_CONNECTED &&
      (sendNow || millis() - lastPost >= pollIntervalMs)) {
    sendNow = false;
    lastPost = millis();
    postTelemetry();
  }
  delay(10);
}
