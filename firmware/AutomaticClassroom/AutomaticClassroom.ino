// Standalone sketch for the ESP-NOW classroom sensor board.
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

// ตั้งเป็น MAC address ที่ AirSense.ino แสดงใน Serial Monitor
uint8_t rightBoardAddress[] = {0x1C, 0xC3, 0xAB, 0xC1, 0x1E, 0x9C};

typedef struct struct_message {
  int msgType; bool pirDetected; int ldrLeft; float tempIn;
  bool leftSensorError; bool acIsOnByIR; int irMode;
  int targetAcTemp; bool systemOff; bool emergencyMode; 
  bool applyTarget;
  uint64_t commandId;
  bool applyLights; bool lightLeft; bool lightRight;
} struct_message;

struct_message outgoingData;
struct_message incomingData;

int currentIrMode = 0;
int tempLearnStep = 20; 
int lastSentAcTemp = -1;
bool isSystemOff = false;
bool isEmergency = false;
bool acStateFromIR = false;
bool lastSendSuccess = false;
bool stateLightLeft = false;

uint64_t irCodePower = 0;
uint64_t irCodeTemp[11];
uint64_t lastCommandId = 0;
uint64_t lastTargetCommandId = 0;

void saveIRCodes() {
  prefs.begin("ir_storage", false);
  prefs.putULong64("power", irCodePower);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    prefs.putULong64(key.c_str(), irCodeTemp[i]);
  }
  prefs.end();
  Serial.println("[FLASH] บันทึกรหัส IR ลงหน่วยความจำถาวรเรียบร้อย!");
}

void loadIRCodes() {
  prefs.begin("ir_storage", true);
  irCodePower = prefs.getULong64("power", 0);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    irCodeTemp[i] = prefs.getULong64(key.c_str(), 0);
  }
  prefs.end();
  Serial.printf("[FLASH] โหลดรหัส IR สำเร็จ (Power: 0x%llX)\n", irCodePower);
}

void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  lastSendSuccess = (status == ESP_NOW_SEND_SUCCESS);
}

void OnDataRecv(const esp_now_recv_info * info, const uint8_t *incomingDataBytes, int len) {
  if (len != sizeof(incomingData)) {
    Serial.printf("[ESP-NOW] ขนาดคำสั่งไม่ถูกต้อง: %d bytes\n", len);
    return;
  }
  memcpy(&incomingData, incomingDataBytes, sizeof(incomingData));
  
  if (incomingData.msgType == 2) {
    if (incomingData.commandId != 0) lastCommandId = incomingData.commandId;

    if (isSystemOff != incomingData.systemOff) {
      isSystemOff = incomingData.systemOff;
      Serial.println(isSystemOff ? "\n[SYNC] สวิตช์ปิดระบบ -> หยุดการทำงานฝั่งซ้าย!" : "\n[SYNC] เปิดสวิตช์ -> กลับมาทำงานปกติ");
    }

    if (isEmergency != incomingData.emergencyMode) {
      isEmergency = incomingData.emergencyMode;
      if (isEmergency) {
        Serial.println("\n[SYNC EMERGENCY] เหตุฉุกเฉิน -> ยิง IR ปิดแอร์ทันที!");
        if (irCodePower != 0) irsend.sendNEC(irCodePower, 32);
        acStateFromIR = false;
      } else {
        Serial.println("\n[SYNC EMERGENCY] ยกเลิกโหมดฉุกเฉินแล้ว");
      }
    }

    if (isSystemOff) return; 

    if (currentIrMode != incomingData.irMode) {
      currentIrMode = incomingData.irMode;
      Serial.println("\n-----------------------------------------");
      if (currentIrMode == 1) Serial.println("[IR MODE 1] เปิดตัวรับ IR เตรียมพร้อม");
      if (currentIrMode == 2) Serial.println("[IR MODE 2] กดปุ่ม Power บนรีโมทเพื่อบันทึกรหัส");
      if (currentIrMode == 3) {
        tempLearnStep = 20;
        Serial.println("[IR MODE 3] กดปุ่มอุณหภูมิ 20°C ไล่ถึง 30°C");
      }
      if (currentIrMode == 0) {
        Serial.println("[IR MODE 0] ปิดตัวรับ IR และบันทึกข้อมูล");
        saveIRCodes();
      }
      Serial.println("-----------------------------------------");
    }

    if (
      currentIrMode == 0 &&
      !isEmergency &&
      incomingData.applyTarget &&
      incomingData.commandId != lastTargetCommandId
    ) {
      lastTargetCommandId = incomingData.commandId;
      lastSentAcTemp = incomingData.targetAcTemp;
      if (lastSentAcTemp == 0) {
        if (irCodePower != 0) {
          Serial.printf("\n[IR SEND] ครบเงื่อนไขไม่มีคน 5 นาที -> ยิงรหัส [ปิดแอร์] (0x%llX)\n", irCodePower);
          irsend.sendNEC(irCodePower, 32);
          acStateFromIR = false;
        } else {
          Serial.println("\n[IR SEND ERROR] ต้องการปิดแอร์ แต่ยังไม่ได้สอนรหัสปุ่ม Power!");
        }
      } else if (lastSentAcTemp >= 20 && lastSentAcTemp <= 30) {
        int idx = lastSentAcTemp - 20;
        if (irCodeTemp[idx] != 0) {
          Serial.printf("\n[IR SEND] คนครบ 1 นาที + อากาศร้อน -> ยิงรหัสเปิด/ปรับแอร์ [%d °C] (0x%llX)\n", lastSentAcTemp, irCodeTemp[idx]);
          irsend.sendNEC(irCodeTemp[idx], 32);
          acStateFromIR = true;
        } else {
          Serial.printf("\n[IR SEND ERROR] ต้องการปรับแอร์ %d °C แต่ยังไม่ได้สอนรหัสนี้!\n", lastSentAcTemp);
        }
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== เริ่มต้นระบบ ESP32 ฝั่งซ้าย (SENSOR & IR HUB) ===");
  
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
  peerInfo.channel = ESPNOW_WIFI_CHANNEL;
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("[ESP-NOW] เพิ่มบอร์ดตัวกลางไม่สำเร็จ");
    return;
  }
  Serial.println("[SYSTEM] บอร์ดฝั่งซ้ายพร้อมทำงาน 100%");
}

void loop() {
  if (!isSystemOff && irrecv.decode(&results)) {
    if (results.value != 0xFFFFFFFFFFFFFFFF) {
      Serial.printf("\n[IR RECV] โปรโตคอล: %s | รหัส: 0x%llX\n", typeToString(results.decode_type).c_str(), results.value);
      if (currentIrMode == 0) {
        acStateFromIR = true;
        Serial.println(" -> ตรวจพบการกดรีโมทแอร์ (สถานะ: แอร์กำลังเปิดอยู่)");
      } else if (currentIrMode == 1) {
        Serial.println(" -> (โหมด 1 เปิดรับเฉยๆ ยังไม่บันทึกรหัส)");
      } else if (currentIrMode == 2) {
        irCodePower = results.value;
        Serial.println(" -> บันทึกรหัส Power สำเร็จ! (แตะบัตรพิเศษรอบ 3 เพื่อสอนอุณหภูมิ)");
      } else if (currentIrMode == 3 && tempLearnStep <= 30) {
        irCodeTemp[tempLearnStep - 20] = results.value;
        Serial.printf(" -> บันทึกรหัส [%d °C] สำเร็จ!\n", tempLearnStep++);
        if (tempLearnStep > 30) Serial.println(" ★ ครบ 30 °C แล้ว! แตะบัตรพิเศษรอบที่ 4 เพื่อปิดและบันทึก");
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
    outgoingData.systemOff = isSystemOff;
    outgoingData.emergencyMode = isEmergency;
    outgoingData.commandId = lastCommandId;

    esp_now_send(rightBoardAddress, (uint8_t *) &outgoingData, sizeof(outgoingData));

    Serial.println("\n--- รายงานสถานะบอร์ดฝั่งซ้าย ---");
    Serial.printf("1. อุณหภูมิในห้อง (DHT11): %.1f°C %s\n", tIn, dhtInErr ? "[! อ่านค่าไม่สำเร็จ เช็กขา D32]" : "[ปกติ]");
    Serial.printf("2. แสงฝั่งซ้าย (LDR): %d (%s)\n", ldrVal, stateLightLeft ? "สว่าง" : "มืด");
    Serial.printf("3. การเคลื่อนไหว (PIR): %s\n", pirVal ? "พบคนเคลื่อนไหว" : "นิ่ง/ไม่มีคน");
    Serial.printf("4. สถานะแอร์ (IR Recv): %s | โหมดเรียนรู้: %d\n", acStateFromIR ? "เปิดอยู่" : "ปิด", currentIrMode);
    Serial.printf("5. ส่งข้อมูลไปบอร์ดขวา: %s\n", lastSendSuccess ? "สำเร็จ (OK)" : "[! ส่งไม่สำเร็จ เช็กไฟบอร์ดขวา]");
    Serial.println("-------------------------------");
  }
}
