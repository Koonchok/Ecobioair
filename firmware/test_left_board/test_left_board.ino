#include <esp_now.h>
#include <WiFi.h>
#include <DHT.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <Preferences.h>

// ==========================================
// 1. กำหนดขา Pin (เรียงจากบนลงล่างฝั่งซ้ายบอร์ด)
// ==========================================
#define LDR_LEFT_PIN   34   // ช่อง 1: เซนเซอร์แสงซ้าย
#define DHT_IN_PIN     32   // ช่อง 2: เซนเซอร์อุณหภูมิในห้อง
#define IR_RECV_PIN    33   // ช่อง 3: ตัวรับสัญญาณรีโมท IR
#define PIR_PIN        25   // ช่อง 4: เซนเซอร์จับการเคลื่อนไหว (ตัวเดียว)
#define IR_SEND_PIN    27   // ช่อง 5: ตัวส่งสัญญาณรีโมท IR

#define DHTTYPE DHT11
DHT dhtIn(DHT_IN_PIN, DHTTYPE);
IRrecv irrecv(IR_RECV_PIN);
IRsend irsend(IR_SEND_PIN);
decode_results results;
Preferences prefs;

// MAC Address ของบอร์ดฝั่งขวา (1C:C3:AB:C1:1E:9C)
uint8_t rightBoardAddress[] = {0x1C, 0xC3, 0xAB, 0xC1, 0x1E, 0x9C};

typedef struct struct_message {
  int msgType;        
  bool pirDetected;   
  int ldrLeft;
  float tempIn;
  bool leftSensorError; // แจ้งเตือนฝั่งขวาหากเซนเซอร์ฝั่งซ้ายอ่านค่าไม่ได้
  int irMode;         
  int targetAcTemp;   
  bool systemOff;     
  bool emergencyMode; 
} struct_message;

struct_message outgoingData;
struct_message incomingData;

int currentIrMode = 0;
int tempLearnStep = 20; 
int lastSentAcTemp = -1;
bool isSystemOff = false;
bool isEmergency = false;

uint64_t irCodePower = 0;
uint64_t irCodeTemp[11]; // 20 - 30 องศา

void saveIRCodes() {
  prefs.begin("ir_storage", false);
  prefs.putULong64("power", irCodePower);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    prefs.putULong64(key.c_str(), irCodeTemp[i]);
  }
  prefs.end();
  Serial.println("[FLASH] บันทึกรหัส IR ทั้งหมดลงหน่วยความจำถาวรเรียบร้อย!");
}

void loadIRCodes() {
  prefs.begin("ir_storage", true);
  irCodePower = prefs.getULong64("power", 0);
  for (int i = 0; i <= 10; i++) {
    String key = "t" + String(i + 20);
    irCodeTemp[i] = prefs.getULong64(key.c_str(), 0);
  }
  prefs.end();
  Serial.println("[FLASH] โหลดรหัส IR จากหน่วยความจำถาวรสำเร็จ");
}

void OnDataRecv(const esp_now_recv_info * info, const uint8_t *incomingDataBytes, int len) {
  memcpy(&incomingData, incomingDataBytes, sizeof(incomingData));
  
  if (incomingData.msgType == 2) {
    if (isSystemOff != incomingData.systemOff) {
      isSystemOff = incomingData.systemOff;
      Serial.println(isSystemOff ? "[SYNC] รับคำสั่งสวิตช์ปิดระบบจากฝั่งขวา -> หยุดการทำงานฝั่งซ้าย!" : "[SYNC] รับคำสั่งเปิดระบบ -> กลับมาทำงานปกติ");
    }

    if (isEmergency != incomingData.emergencyMode) {
      isEmergency = incomingData.emergencyMode;
      if (isEmergency) {
        Serial.println("[SYNC EMERGENCY] รับสัญญาณปุ่มฉุกเฉิน! -> สั่งยิง IR ปิดแอร์ทันที!");
        if (irCodePower != 0) irsend.sendNEC(irCodePower, 32);
      } else {
        Serial.println("[SYNC EMERGENCY] ยกเลิกโหมดฉุกเฉินแล้ว");
      }
    }

    if (isSystemOff) return; 

    if (currentIrMode != incomingData.irMode) {
      currentIrMode = incomingData.irMode;
      Serial.println("-----------------------------------------");
      if (currentIrMode == 1) Serial.println("[IR MODE 1] เปิดตัวรับ IR เตรียมพร้อม (ยังไม่จำรหัส)");
      if (currentIrMode == 2) Serial.println("[IR MODE 2] พร้อมรับรหัสปุ่ม เปิด/ปิด (Power) กดรีโมทได้เลย!");
      if (currentIrMode == 3) {
        tempLearnStep = 20;
        Serial.println("[IR MODE 3] พร้อมรับรหัสอุณหภูมิ เริ่มกดปุ่ม 20°C ไล่ไปถึง 30°C ได้เลย!");
      }
      if (currentIrMode == 0) {
        Serial.println("[IR MODE 0] ปิดตัวรับ IR แล้ว");
        saveIRCodes();
      }
      Serial.println("-----------------------------------------");
    }

    if (currentIrMode == 0 && !isEmergency && incomingData.targetAcTemp != lastSentAcTemp) {
      lastSentAcTemp = incomingData.targetAcTemp;
      if (lastSentAcTemp == 0) {
        if (irCodePower != 0) {
          Serial.printf("[IR SEND] ไม่มีคนในห้อง -> ยิงรหัส [ปิดแอร์] (0x%llX)\n", irCodePower);
          irsend.sendNEC(irCodePower, 32);
        } else {
          Serial.println("[IR SEND ERROR] ต้องการปิดแอร์ แต่ยังไม่ได้สอนรหัสปุ่ม Power!");
        }
      } else if (lastSentAcTemp >= 20 && lastSentAcTemp <= 30) {
        int idx = lastSentAcTemp - 20;
        if (irCodeTemp[idx] != 0) {
          Serial.printf("[IR SEND] ประหยัดพลังงาน -> ยิงรหัสปรับแอร์เป็น [%d °C] (0x%llX)\n", lastSentAcTemp, irCodeTemp[idx]);
          irsend.sendNEC(irCodeTemp[idx], 32);
        } else {
          Serial.printf("[IR SEND ERROR] ต้องการปรับแอร์ %d °C แต่ยังไม่ได้สอนรหัสนี้!\n", lastSentAcTemp);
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
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] เริ่มต้น ESP-NOW ล้มเหลว!");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, rightBoardAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
  Serial.println("[SYSTEM] เชื่อมต่อ ESP-NOW กับฝั่งขวาพร้อมทำงาน");
}

void loop() {
  if (isSystemOff) {
    delay(200);
    return;
  }

  if (currentIrMode > 0 && irrecv.decode(&results)) {
    if (results.value != 0xFFFFFFFFFFFFFFFF) { 
      Serial.printf("[IR RECV] ยี่ห้อ/โปรโตคอล: %s | รหัสที่รับได้: 0x%llX\n", typeToString(results.decode_type).c_str(), results.value);

      if (currentIrMode == 1) {
        Serial.println(" -> (อยู่ในโหมด 1 เปิดรับเฉยๆ ยังไม่บันทึก)");
      } 
      else if (currentIrMode == 2) {
        irCodePower = results.value;
        Serial.println(" -> บันทึกรหัส [เปิด/ปิด แอร์] สำเร็จ! (แตะบัตรพิเศษรอบ 3 เพื่อสอนอุณหภูมิ)");
      } 
      else if (currentIrMode == 3) {
        if (tempLearnStep <= 30) {
          irCodeTemp[tempLearnStep - 20] = results.value;
          Serial.printf(" -> บันทึกรหัสอุณหภูมิ [%d °C] สำเร็จ!\n", tempLearnStep);
          tempLearnStep++;
          if (tempLearnStep <= 30) {
            Serial.printf("    (ลำดับถัดไป: กรุณากดปุ่ม %d °C บนรีโมท)\n", tempLearnStep);
          } else {
            Serial.println("    ★ ครบ 30 °C แล้ว! กรุณาแตะบัตรพิเศษรอบที่ 4 เพื่อปิดและบันทึก");
          }
        }
      }
    }
    irrecv.resume();
  }

  // อ่านค่าเซนเซอร์และตรวจสอบความผิดปกติทุก 2 วินาที
  static unsigned long lastSend = 0;
  if (millis() - lastSend > 2000) {
    lastSend = millis();
    
    bool pirVal = digitalRead(PIR_PIN);
    int ldrVal = analogRead(LDR_LEFT_PIN);
    float tIn = dhtIn.readTemperature();

    // ตรวจสอบว่าอ่านค่าอะไรไม่สำเร็จบ้าง
    bool dhtInErr = isnan(tIn);
    bool ldrLeftErr = (ldrVal == 0 || ldrVal == 4095); // ค่าติดขอบสุดแสดงว่าสายหลุดหรือช็อต

    if (dhtInErr) {
      Serial.println("[LEFT ERROR] อ่านค่า DHT (อุณหภูมิในห้อง) ฝั่งซ้ายไม่สำเร็จ! (เช็กสาย D32 / ไฟเลี้ยง)");
      tIn = 25.0; // ใช้ค่าสำรองชั่วคราว
    }
    if (ldrLeftErr) {
      Serial.printf("[LEFT ERROR] อ่านค่า LDR (แสงฝั่งซ้าย) ผิดปกติ (ค่า = %d)! (เช็กสาย D34)\n", ldrVal);
    }

    outgoingData.msgType = 1;
    outgoingData.pirDetected = pirVal;
    outgoingData.ldrLeft = ldrVal;
    outgoingData.tempIn = tIn;
    outgoingData.leftSensorError = (dhtInErr || ldrLeftErr);

    Serial.printf("[LEFT SENSOR] อุณหภูมิในห้อง: %.1f°C | แสงซ้าย: %d | การเคลื่อนไหว(PIR): %s\n", 
                  outgoingData.tempIn, outgoingData.ldrLeft, outgoingData.pirDetected ? "พบคน" : "นิ่ง");

    esp_now_send(rightBoardAddress, (uint8_t *) &outgoingData, sizeof(outgoingData));
  }
}
