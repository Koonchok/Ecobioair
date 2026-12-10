#include <Arduino.h>
#include <ESP_I2S.h>
#include <math.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <DHT.h>
#include <Preferences.h>

#define SS_PIN          5
#define RST_PIN         22
#define SERVO_LEFT_PIN  25
#define SERVO_RIGHT_PIN 26
#define LDR_RIGHT_PIN   34
#define DHT_OUT_PIN     4

#define LED_RED_PIN     27
#define LED_YELLOW_PIN  14
#define LED_BLUE_PIN    12
#define LED_GREEN_PIN   13
#define BTN_YELLOW_PIN  33
#define SWITCH_OFF_PIN  15

#define I2S_BCLK_PIN    17
#define I2S_LRC_PIN     21
#define I2S_DOUT_PIN    16
#define SAMPLE_RATE     16000
#define VOLUME_GAIN     0.85f
#define ESPNOW_WIFI_CHANNEL 1

String MASTER_UID = "A5 FB F4 06";
String irSpecialUID = "";
uint8_t leftBoardAddress[] = {0x08, 0xD1, 0xF9, 0x54, 0x99, 0x00};

I2SClass i2s;
MFRC522 rfid(SS_PIN, RST_PIN);
Servo servoLeft;
Servo servoRight;
DHT dhtOut(DHT_OUT_PIN, DHT11);
Preferences prefs;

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

struct_message incomingData;
struct_message outgoingData;

struct Phoneme { float f0; float f1; float f2; int durationMs; bool isNoise; float gain; };

const Phoneme voiceAirOn[] = {
  {150,550,1850,180,false,1.0f},{140,450,1500,100,false,0.8f},{0,0,0,80,false,0},
  {135,650,1000,180,false,1.0f},{125,300,1200,120,false,0.8f}
};
const Phoneme voiceLightOn[] = {
  {145,350,1000,90,false,0.8f},{160,750,1200,170,false,1.0f},{140,300,1700,70,true,0.5f},
  {0,0,0,80,false,0},{135,650,1000,180,false,1.0f},{125,300,1200,120,false,0.8f}
};
const Phoneme voiceError[] = {
  {130,480,1350,160,false,1.0f},{0,0,0,50,false,0},{115,450,1200,200,false,1.0f}
};

void setupI2S() {
  i2s.setPins(I2S_BCLK_PIN, I2S_LRC_PIN, I2S_DOUT_PIN);
  i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
}

void playTone(float freq, int durationMs) {
  int totalSamples = (SAMPLE_RATE * durationMs) / 1000;
  int16_t stereoBuf[2];
  for (int i = 0; i < totalSamples; i++) {
    int16_t out = (int16_t)(sinf(2.0f * PI * freq * ((float)i / SAMPLE_RATE)) * VOLUME_GAIN * 18000.0f);
    stereoBuf[0] = out; stereoBuf[1] = out;
    i2s.write((uint8_t *)stereoBuf, sizeof(stereoBuf));
  }
}

void playSpeech(const Phoneme* speech, int count) {
  int16_t stereoBuf[2];
  float phase = 0.0f;
  for (int k = 0; k < count; k++) {
    Phoneme p = speech[k];
    int totalSamples = (SAMPLE_RATE * p.durationMs) / 1000;
    for (int i = 0; i < totalSamples; i++) {
      float env = 1.0f;
      int fade = SAMPLE_RATE * 0.015;
      if (i < fade) env = (float)i / fade;
      else if (i > totalSamples - fade) env = (float)(totalSamples - i) / fade;
      float sampleVal = 0.0f;
      if (p.gain > 0.0f) {
        if (p.isNoise) sampleVal = ((float)random(-1000, 1000) / 1000.0f) * 0.5f;
        else {
          phase += (2.0f * PI * p.f0) / SAMPLE_RATE;
          if (phase > 2.0f * PI) phase -= 2.0f * PI;
          float glottal = sinf(phase) + 0.5f * sinf(2.0f * phase);
          float t = (float)i / SAMPLE_RATE;
          float formant = 0.6f * sinf(2.0f * PI * p.f1 * t) + 0.4f * sinf(2.0f * PI * p.f2 * t);
          sampleVal = (glottal * 0.5f + formant * 0.5f);
        }
      }
      int32_t out = constrain((int32_t)(sampleVal * env * p.gain * VOLUME_GAIN * 22000.0f), -32768, 32767);
      stereoBuf[0] = out; stereoBuf[1] = out;
      i2s.write((uint8_t *)stereoBuf, sizeof(stereoBuf));
    }
  }
  int16_t silence[2] = {0, 0};
  for (int i = 0; i < 160; i++) i2s.write((uint8_t *)silence, sizeof(silence));
}

bool registerMode = false;
String lastScannedUID = "";
unsigned long lastScanTime = 0;
int irTapCounter = 0;

bool pirState = false;
int ldrLeftVal = 4095;
float tempInVal = 25.0;
bool leftBoardSensorErr = false;
bool acIsOnFromIR = false;
unsigned long lastMotionTime = 0;
unsigned long lastLeftBoardRecv = 0;
bool buzzerMuted = false;

int currentLeftAngle = 0;
int currentRightAngle = 0;
unsigned long lastServoStep = 0;
bool stateLightLeft = false;
bool stateLightRight = false;
int sweepStateLeft = 0;
int sweepStateRight = 0;

unsigned long motionSessionStart = 0;
bool roomOccupiedConfirmed = false;
bool hasAutoTurnedOff = false;
bool hasAutoTurnedOn = false;

void triggerSweepByLight() {
  if (stateLightRight && !stateLightLeft) {
    sweepStateRight = 1;
    Serial.println(" -> สว่างขวา: หมุนมอเตอร์ขวา");
  } else if (stateLightLeft && !stateLightRight) {
    sweepStateLeft = 1;
    Serial.println(" -> สว่างซ้าย: หมุนมอเตอร์ซ้าย");
  } else {
    sweepStateLeft = 1;
    sweepStateRight = 1;
    Serial.println(" -> หมุนมอเตอร์ทั้งซ้ายและขวา");
  }
}

void syncControlToLeft(int irModeVal, int acTempVal, bool sysOffVal) {
  outgoingData.msgType = 2;
  outgoingData.irMode = irModeVal;
  outgoingData.targetAcTemp = acTempVal;
  outgoingData.applyTarget = acTempVal >= 0;
  outgoingData.systemOff = sysOffVal;
  esp_now_send(leftBoardAddress, (uint8_t *)&outgoingData, sizeof(outgoingData));
}

void OnDataRecv(const esp_now_recv_info *info, const uint8_t *incomingDataBytes, int len) {
  if (len != sizeof(incomingData)) return;
  memcpy(&incomingData, incomingDataBytes, sizeof(incomingData));
  if (incomingData.msgType == 1) {
    lastLeftBoardRecv = millis();
    pirState = incomingData.pirDetected;
    ldrLeftVal = incomingData.ldrLeft;
    tempInVal = incomingData.tempIn;
    leftBoardSensorErr = incomingData.leftSensorError;
    acIsOnFromIR = incomingData.acIsOnByIR;
    if (pirState) lastMotionTime = millis();
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32 ฝั่งขวา (MASTER CONTROL) ===");
  setupI2S();
  SPI.begin();
  rfid.PCD_Init();

  byte rfidVer = rfid.PCD_ReadRegister(rfid.VersionReg);
  if (rfidVer == 0x00 || rfidVer == 0xFF) Serial.println("[HARDWARE ERROR] RFID ไม่ตอบสนอง");
  else Serial.printf("[HARDWARE OK] RFID v0x%02X\n", rfidVer);

  prefs.begin("rfid_db", true);
  irSpecialUID = prefs.getString("special_ir", "");
  prefs.end();

  servoLeft.attach(SERVO_LEFT_PIN);
  servoRight.attach(SERVO_RIGHT_PIN);
  servoLeft.write(90); servoRight.write(90);
  delay(800);
  servoLeft.write(0); servoRight.write(0);

  dhtOut.begin();
  pinMode(LED_RED_PIN, OUTPUT); digitalWrite(LED_RED_PIN, LOW);
  pinMode(LED_YELLOW_PIN, OUTPUT);
  pinMode(LED_BLUE_PIN, OUTPUT);
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(BTN_YELLOW_PIN, INPUT_PULLUP);
  pinMode(SWITCH_OFF_PIN, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(ESPNOW_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] เริ่มต้นไม่สำเร็จ");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, leftBoardAddress, 6);
  peerInfo.channel = ESPNOW_WIFI_CHANNEL;
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
  Serial.println("[SYSTEM] ฝั่งขวาพร้อมทำงาน");
}

void loop() {
  static bool wasSwitchedOff = false;
  if (digitalRead(SWITCH_OFF_PIN) == HIGH) {
    digitalWrite(LED_RED_PIN, LOW); digitalWrite(LED_YELLOW_PIN, LOW);
    digitalWrite(LED_BLUE_PIN, LOW); digitalWrite(LED_GREEN_PIN, LOW);
    servoLeft.write(0); servoRight.write(0);
    currentLeftAngle = 0; currentRightAngle = 0; sweepStateLeft = 0; sweepStateRight = 0;
    if (!wasSwitchedOff) {
      Serial.println("[SWITCH] ปิดระบบทั้ง 2 บอร์ด");
      syncControlToLeft(0, -1, true);
      wasSwitchedOff = true;
    }
    delay(200); return;
  } else if (wasSwitchedOff) {
    Serial.println("[SWITCH] เปิดระบบปกติ");
    syncControlToLeft(0, -1, false);
    lastLeftBoardRecv = millis();
    wasSwitchedOff = false;
  }

  static unsigned long lastBtnPress = 0;
  if (millis() - lastBtnPress > 300 && digitalRead(BTN_YELLOW_PIN) == LOW) {
    buzzerMuted = true;
    Serial.println("[BUTTON] กดปุ่มเหลือง -> ปิดเสียงพูดชั่วคราว");
    lastBtnPress = millis();
  }

  float tempOut = dhtOut.readTemperature();
  bool dhtOutErr = isnan(tempOut);
  if (dhtOutErr) tempOut = 32.0;
  bool leftBoardLost = (millis() - lastLeftBoardRecv > 5000);
  byte rfidVer = rfid.PCD_ReadRegister(rfid.VersionReg);
  bool rfidErr = (rfidVer == 0x00 || rfidVer == 0xFF);
  bool anySensorError = (dhtOutErr || rfidErr || leftBoardLost || leftBoardSensorErr);

  int ldrRightVal = analogRead(LDR_RIGHT_PIN);
  if (ldrLeftVal < 3750) stateLightLeft = true;
  else if (ldrLeftVal > 4050) stateLightLeft = false;

  if (ldrRightVal < 3750) stateLightRight = true;
  else if (ldrRightVal > 4050) stateLightRight = false;

  bool isBright = (stateLightLeft || stateLightRight);
  bool bothLdrHaveLight = (stateLightLeft && stateLightRight);

  if (pirState) {
    if (motionSessionStart == 0) motionSessionStart = millis();
    if (!roomOccupiedConfirmed && (millis() - motionSessionStart >= 60000)) {
      roomOccupiedConfirmed = true;
      lastMotionTime = millis();
      Serial.println("[MOTION] พบคนครบ 1 นาทีแล้ว");
    }
  } else if (!roomOccupiedConfirmed && (millis() - lastMotionTime > 10000)) {
    motionSessionStart = 0;
  }

  bool noPeople5Mins = (roomOccupiedConfirmed && !pirState && (millis() - lastMotionTime >= 300000));
  bool forgotLight = (bothLdrHaveLight && noPeople5Mins);
  bool forgotAc = (acIsOnFromIR && noPeople5Mins);

  digitalWrite(LED_RED_PIN, LOW);
  digitalWrite(LED_YELLOW_PIN, anySensorError ? HIGH : LOW);
  digitalWrite(LED_BLUE_PIN, forgotAc ? HIGH : LOW);
  digitalWrite(LED_GREEN_PIN, forgotLight ? HIGH : LOW);

  if (isBright) {
    hasAutoTurnedOn = false;
    if (roomOccupiedConfirmed) {
      if (hasAutoTurnedOff) {
        Serial.println("[SERVO] สว่าง + คนกลับครบ 1 นาที -> 90°→0°");
        triggerSweepByLight();
        hasAutoTurnedOff = false;
        lastMotionTime = millis();
      } else if (noPeople5Mins) {
        Serial.println("[SERVO] สว่าง + นิ่งครบ 5 นาที -> ปิดไฟ 90°→0°");
        triggerSweepByLight();
        hasAutoTurnedOff = true;
        roomOccupiedConfirmed = false;
        motionSessionStart = 0;
      }
    }
  } else {
    hasAutoTurnedOff = false;
    if (roomOccupiedConfirmed && !hasAutoTurnedOn) {
      Serial.println("[SERVO] มืด + คนครบ 1 นาที -> เปิดไฟ 90°→0°");
      triggerSweepByLight();
      hasAutoTurnedOn = true;
    }
  }

  if (millis() - lastServoStep >= 15) {
    lastServoStep = millis();
    if (sweepStateLeft == 1) {
      currentLeftAngle += 2;
      if (currentLeftAngle >= 90) { currentLeftAngle = 90; sweepStateLeft = 2; }
    } else if (sweepStateLeft == 2) {
      currentLeftAngle -= 2;
      if (currentLeftAngle <= 0) { currentLeftAngle = 0; sweepStateLeft = 0; }
    }
    if (sweepStateRight == 1) {
      currentRightAngle += 2;
      if (currentRightAngle >= 90) { currentRightAngle = 90; sweepStateRight = 2; }
    } else if (sweepStateRight == 2) {
      currentRightAngle -= 2;
      if (currentRightAngle <= 0) { currentRightAngle = 0; sweepStateRight = 0; }
    }
    servoLeft.write(currentLeftAngle);
    servoRight.write(currentRightAngle);
  }

  static unsigned long lastVoiceAlert = 0;
  if (!buzzerMuted && (millis() - lastVoiceAlert > 5000)) {
    if (forgotAc) {
      lastVoiceAlert = millis();
      Serial.println("[VOICE] Air On");
      playTone(600, 120); playTone(800, 120);
      playSpeech(voiceAirOn, sizeof(voiceAirOn) / sizeof(voiceAirOn[0]));
    } else if (forgotLight) {
      lastVoiceAlert = millis();
      Serial.println("[VOICE] Light On");
      playTone(700, 120); playTone(900, 120);
      playSpeech(voiceLightOn, sizeof(voiceLightOn) / sizeof(voiceLightOn[0]));
    } else if (anySensorError) {
      lastVoiceAlert = millis();
      Serial.println("[VOICE] Error");
      playTone(400, 250);
      playSpeech(voiceError, sizeof(voiceError) / sizeof(voiceError[0]));
    }
  }

  if (!rfidErr && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      uid += String(rfid.uid.uidByte[i] < 0x10 ? " 0" : " ");
      uid += String(rfid.uid.uidByte[i], HEX);
    }
    uid.toUpperCase(); uid.trim();
    Serial.println("\n[RFID] UID: " + uid);

    if (uid == MASTER_UID) {
      registerMode = !registerMode; lastScannedUID = "";
      Serial.println(registerMode ? " -> เข้าโหมดลงทะเบียน" : " -> ออกโหมดลงทะเบียน");
    } else if (registerMode) {
      prefs.begin("rfid_db", false);
      if (uid == lastScannedUID && (millis() - lastScanTime < 5000)) {
        prefs.remove(uid.c_str());
        if (uid == irSpecialUID) { irSpecialUID = ""; prefs.remove("special_ir"); }
        Serial.println(" -> ลบบัตร: " + uid);
        lastScannedUID = "";
      } else {
        prefs.putBool(uid.c_str(), true);
        if (irSpecialUID == "") {
          irSpecialUID = uid; prefs.putString("special_ir", uid);
          Serial.println(" -> ตั้งเป็นบัตรพิเศษ IR: " + uid);
        } else {
          Serial.println(" -> เพิ่มบัตร: " + uid);
        }
        lastScannedUID = uid; lastScanTime = millis();
      }
      prefs.end();
    } else if (uid == irSpecialUID && irSpecialUID != "") {
      irTapCounter = (irTapCounter % 4) + 1;
      int sendMode = (irTapCounter == 4) ? 0 : irTapCounter;
      syncControlToLeft(sendMode, -1, false);
      Serial.printf(" -> บัตรพิเศษ IR รอบ %d\n", irTapCounter);
      if (irTapCounter == 4) irTapCounter = 0;
    } else {
      prefs.begin("rfid_db", true);
      bool ok = prefs.getBool(uid.c_str(), false);
      prefs.end();
      Serial.println(ok ? " -> ผ่าน" : " -> ไม่รู้จักบัตร");
    }
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
  }

  static unsigned long lastStatusPrint = 0;
  if (millis() - lastStatusPrint > 3000) {
    lastStatusPrint = millis();
    int recTemp = -1;
    if (noPeople5Mins) {
      recTemp = 0;
    } else if (roomOccupiedConfirmed) {
      if (tempOut >= 35.0 || tempInVal >= 31.0) recTemp = 25;
      else if (tempOut >= 30.0 || tempInVal >= 28.0) recTemp = 26;
      else if (tempInVal >= 27.0) recTemp = 27;
    }
    syncControlToLeft((irTapCounter == 4) ? 0 : irTapCounter, recTemp, false);

    unsigned long activeSec = (motionSessionStart > 0) ? (millis() - motionSessionStart) / 1000 : 0;
    unsigned long idleSec = (!pirState && lastMotionTime > 0) ? (millis() - lastMotionTime) / 1000 : 0;

    Serial.println("\n================ สถานะระบบ ================");
    Serial.printf("1. อุณหภูมิ: ใน = %.1f°C | นอก = %.1f°C\n", tempInVal, tempOut);
    Serial.printf("2. LDR: ซ้าย = %d (%s) | ขวา = %d (%s)\n",
                  ldrLeftVal, stateLightLeft ? "สว่าง" : "มืด", ldrRightVal, stateLightRight ? "สว่าง" : "มืด");
    Serial.printf("3. PIR: %s | สะสม: %lu/60 วิ (%s) | นิ่ง: %lu/300 วิ\n",
                  pirState ? "พบคน" : "นิ่ง", activeSec > 60 ? 60 : activeSec, roomOccupiedConfirmed ? "ยืนยัน" : "รอ", idleSec);
    Serial.printf("4. Servo: ซ้าย=%d° ขวา=%d° | แอร์: %s\n",
                  currentLeftAngle, currentRightAngle, recTemp == -1 ? "รอ" : (recTemp == 0 ? "ปิด" : (String(recTemp) + "°C").c_str()));
    Serial.printf("5. LED: เหลือง=%d | ฟ้า=%d | เขียว=%d\n", anySensorError, forgotAc, forgotLight);
    if (anySensorError) {
      Serial.println("6. [!] อุปกรณ์มีปัญหา:");
      if (dhtOutErr)          Serial.println("   - DHT11 ขวา (D4)");
      if (rfidErr)            Serial.println("   - RFID RC522 (SPI)");
      if (leftBoardLost)      Serial.println("   - บอร์ดซ้ายขาดการติดต่อ > 5 วิ");
      if (leftBoardSensorErr) Serial.println("   - DHT11 ซ้าย (D32)");
    } else {
      Serial.println("6. ปกติทุกตัว");
    }
    Serial.println("==========================================");
  }
}
