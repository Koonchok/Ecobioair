#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <DHT.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <Preferences.h>

#define LDR_LEFT_PIN   34
#define DHT_IN_PIN     32
#define IR_RECV_PIN    33
#define PIR_PIN        25
#define IR_SEND_PIN    27
#define ESPNOW_WIFI_CHANNEL 1

#define DHTTYPE DHT11
DHT dhtIn(DHT_IN_PIN, DHTTYPE);
IRrecv irrecv(IR_RECV_PIN);
IRsend irsend(IR_SEND_PIN);
decode_results results;
Preferences prefs;

uint8_t rightBoardAddress[] = {0x1C, 0xC3, 0xAB, 0xC1, 0x1E, 0x9C};
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct struct_message {
  int msgType; bool pirDetected; int ldrLeft; float tempIn;
  bool leftSensorError; bool acIsOnByIR; int irMode;
  int targetAcTemp; bool systemOff;
  bool emergencyMode; bool applyTarget; uint64_t commandId;
  bool applyLights; bool lightLeft; bool lightRight;
  bool rightBoardOnline; float tempOut; int ldrRight;
  bool rightSensorError; bool rfidError;
  bool roomLightLeft; bool roomLightRight; bool roomOccupiedConfirmed;
  uint32_t activeSec; uint32_t idleSec;
  int servoLeftAngle; int servoRightAngle; int recommendedAcTemp;
  bool forgottenAc; bool forgottenLight;
  bool ledYellow; bool ledBlue; bool ledGreen;
} struct_message;

struct_message outgoingData;
struct_message incomingData;
struct_message rightTelemetry;
bool hasRightTelemetry = false;
unsigned long lastRightTelemetryRecv = 0;
uint64_t lastCommandId = 0;

int currentIrMode = 0;
int tempLearnStep = 20;
int lastSentAcTemp = -1;
bool isSystemOff = false;
bool acStateFromIR = false;
bool lastSendSuccess = false;
bool stateLightLeft = false;
bool isEmergency = false;

uint64_t irCodePower = 0;
uint64_t irCodeTemp[11];
uint64_t lastTargetCommandId = 0;

void saveIRCodes() {
  prefs.begin("ir_storage", false);
  prefs.putULong64("power", irCodePower);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    prefs.putULong64(key.c_str(), irCodeTemp[i]);
  }
  prefs.end();
  Serial.println("[FLASH] บันทึกรหัส IR ถาวรแล้ว");
}

void loadIRCodes() {
  prefs.begin("ir_storage", true);
  irCodePower = prefs.getULong64("power", 0);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    irCodeTemp[i] = prefs.getULong64(key.c_str(), 0);
  }
  prefs.end();
  Serial.printf("[FLASH] โหลดรหัส IR (Power: 0x%llX)\n", irCodePower);
}

void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  lastSendSuccess = (status == ESP_NOW_SEND_SUCCESS);
}

void OnDataRecv(const esp_now_recv_info *info, const uint8_t *incomingDataBytes, int len) {
  if (len != sizeof(incomingData)) return;
  memcpy(&incomingData, incomingDataBytes, sizeof(incomingData));
  if (incomingData.msgType == 3) {
    rightTelemetry = incomingData;
    hasRightTelemetry = true;
    lastRightTelemetryRecv = millis();
    return;
  }
  if (incomingData.msgType != 2) return;

  if (isSystemOff != incomingData.systemOff) {
    isSystemOff = incomingData.systemOff;
    Serial.println(isSystemOff ? "\n[SYNC] ปิดระบบฝั่งซ้าย" : "\n[SYNC] เปิดระบบฝั่งซ้าย");
  }
  if (incomingData.commandId != 0) lastCommandId = incomingData.commandId;
  if (isEmergency != incomingData.emergencyMode) {
    isEmergency = incomingData.emergencyMode;
    if (isEmergency) {
      Serial.println("\n[SYNC EMERGENCY] ยิง IR ปิดแอร์ทันที");
      if (irCodePower != 0) {
        irsend.sendNEC(irCodePower, 32);
        acStateFromIR = false;
      } else {
        Serial.println("[IR SEND ERROR] ยังไม่ได้สอนปุ่ม Power");
      }
    }
  }
  if (isSystemOff) return;

  if (currentIrMode != incomingData.irMode) {
    currentIrMode = incomingData.irMode;
    if (currentIrMode == 1) Serial.println("\n[IR MODE 1] เปิดรับ IR เตรียมพร้อม");
    if (currentIrMode == 2) Serial.println("\n[IR MODE 2] กดปุ่ม Power บนรีโมท");
    if (currentIrMode == 3) {
      tempLearnStep = 20;
      Serial.println("\n[IR MODE 3] กด 20°C ไล่ถึง 30°C");
    }
    if (currentIrMode == 0) {
      Serial.println("\n[IR MODE 0] ปิดรับ IR และบันทึก");
      saveIRCodes();
    }
  }

  const bool newTargetCommand = incomingData.commandId != 0
    ? incomingData.commandId != lastTargetCommandId
    : incomingData.targetAcTemp != lastSentAcTemp;
  if (currentIrMode == 0 && !isEmergency && incomingData.applyTarget && newTargetCommand) {
    if (incomingData.commandId != 0) lastTargetCommandId = incomingData.commandId;
    lastSentAcTemp = incomingData.targetAcTemp;
    if (lastSentAcTemp == 0) {
      if (irCodePower != 0) {
        Serial.printf("\n[IR SEND] ปิดแอร์ (0x%llX)\n", irCodePower);
        irsend.sendNEC(irCodePower, 32);
        acStateFromIR = false;
      } else {
        Serial.println("\n[IR SEND ERROR] ยังไม่ได้สอนปุ่ม Power");
      }
    } else if (lastSentAcTemp >= 20 && lastSentAcTemp <= 30) {
      int idx = lastSentAcTemp - 20;
      if (irCodeTemp[idx] != 0) {
        Serial.printf("\n[IR SEND] เปิด/ปรับแอร์ %d°C (0x%llX)\n", lastSentAcTemp, irCodeTemp[idx]);
        irsend.sendNEC(irCodeTemp[idx], 32);
        acStateFromIR = true;
      } else {
        Serial.printf("\n[IR SEND ERROR] ยังไม่ได้สอน %d°C\n", lastSentAcTemp);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32 ฝั่งซ้าย (SENSOR & IR) ===");

  pinMode(PIR_PIN, INPUT);
  dhtIn.begin();
  irrecv.enableIRIn();
  irsend.begin();
  loadIRCodes();

  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(ESPNOW_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] เริ่มต้นไม่สำเร็จ");
    return;
  }
  esp_now_register_send_cb(OnDataSent);
  esp_now_register_recv_cb(OnDataRecv);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, rightBoardAddress, 6);
  esp_now_add_peer(&peerInfo);
  esp_now_peer_info_t broadcastPeer = {};
  memcpy(broadcastPeer.peer_addr, broadcastAddress, 6);
  broadcastPeer.channel = 0;
  broadcastPeer.encrypt = false;
  esp_now_add_peer(&broadcastPeer);
  Serial.println("[SYSTEM] ฝั่งซ้ายพร้อมทำงาน");
}

void loop() {
  if (!isSystemOff && irrecv.decode(&results)) {
    if (results.value != 0xFFFFFFFFFFFFFFFF) {
      Serial.printf("\n[IR RECV] %s | 0x%llX\n", typeToString(results.decode_type).c_str(), results.value);
      if (currentIrMode == 0) {
        acStateFromIR = true;
        lastSentAcTemp = -1; // ปลดล็อกให้สั่งปิดรอบใหม่ได้
        Serial.println(" -> กดรีโมทเอง (แอร์เปิด)");
      } else if (currentIrMode == 2) {
        irCodePower = results.value;
        Serial.println(" -> จำ Power แล้ว");
      } else if (currentIrMode == 3 && tempLearnStep <= 30) {
        irCodeTemp[tempLearnStep - 20] = results.value;
        Serial.printf(" -> จำ %d°C แล้ว\n", tempLearnStep++);
        if (tempLearnStep > 30) Serial.println(" -> ครบ 30°C แตะบัตรพิเศษรอบ 4 เพื่อบันทึก");
      }
    }
    irrecv.resume();
  }

  static unsigned long lastSend = 0;
  if (millis() - lastSend > 2500) {
    lastSend = millis();
    bool pirVal = digitalRead(PIR_PIN);
    int ldrVal = analogRead(LDR_LEFT_PIN);

    if (ldrVal < 3750) stateLightLeft = true;
    else if (ldrVal > 4050) stateLightLeft = false;

    float tIn = dhtIn.readTemperature();
    bool dhtInErr = isnan(tIn);
    if (dhtInErr) tIn = 25.0;

    outgoingData.msgType = 1;
    outgoingData.pirDetected = pirVal;
    outgoingData.ldrLeft = ldrVal;
    outgoingData.tempIn = tIn;
    outgoingData.leftSensorError = dhtInErr;
    outgoingData.acIsOnByIR = acStateFromIR;
    outgoingData.irMode = currentIrMode;
    outgoingData.systemOff = isSystemOff;
    outgoingData.emergencyMode = isEmergency;
    outgoingData.commandId = lastCommandId;
    outgoingData.rightBoardOnline =
      hasRightTelemetry && millis() - lastRightTelemetryRecv <= 5000;
    outgoingData.tempOut = rightTelemetry.tempOut;
    outgoingData.ldrRight = rightTelemetry.ldrRight;
    outgoingData.rightSensorError = rightTelemetry.rightSensorError;
    outgoingData.rfidError = rightTelemetry.rfidError;
    outgoingData.roomLightLeft = stateLightLeft;
    outgoingData.roomLightRight = rightTelemetry.roomLightRight;
    outgoingData.roomOccupiedConfirmed = rightTelemetry.roomOccupiedConfirmed;
    outgoingData.activeSec = rightTelemetry.activeSec;
    outgoingData.idleSec = rightTelemetry.idleSec;
    outgoingData.servoLeftAngle = rightTelemetry.servoLeftAngle;
    outgoingData.servoRightAngle = rightTelemetry.servoRightAngle;
    outgoingData.recommendedAcTemp = rightTelemetry.recommendedAcTemp;
    outgoingData.forgottenAc = rightTelemetry.forgottenAc;
    outgoingData.forgottenLight = rightTelemetry.forgottenLight;
    outgoingData.ledYellow = rightTelemetry.ledYellow;
    outgoingData.ledBlue = rightTelemetry.ledBlue;
    outgoingData.ledGreen = rightTelemetry.ledGreen;

    esp_now_send(rightBoardAddress, (uint8_t *)&outgoingData, sizeof(outgoingData));
    esp_now_send(broadcastAddress, (uint8_t *)&outgoingData, sizeof(outgoingData));

    Serial.println("\n--- ฝั่งซ้าย ---");
    Serial.printf("1. DHT11 ในห้อง: %.1f°C %s\n", tIn, dhtInErr ? "[! เช็ก D32]" : "[OK]");
    Serial.printf("2. LDR ซ้าย: %d (%s)\n", ldrVal, stateLightLeft ? "สว่าง" : "มืด");
    Serial.printf("3. PIR: %s\n", pirVal ? "พบคน" : "นิ่ง");
    Serial.printf("4. แอร์(IR): %s | โหมดสอน: %d\n", acStateFromIR ? "เปิด" : "ปิด", currentIrMode);
    Serial.printf("5. ส่งไปขวา: %s\n", lastSendSuccess ? "OK" : "[! ไม่สำเร็จ]");
  }
}
