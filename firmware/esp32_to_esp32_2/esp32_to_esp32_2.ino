#include <esp_now.h>
#include <WiFi.h>

#define LED_PIN 2 // ขาไฟ LED สีน้ำเงินบนบอร์ด ESP32 ทั่วไป
bool ledState = false;

// โครงสร้างข้อมูลที่รับ (ต้องตรงกับฝั่งตัวส่งทุกตัวอักษร)
typedef struct struct_message {
  char text[32];
  int counter;
} struct_message;

struct_message myData;

// ฟังก์ชันทำงานอัตโนมัติเมื่อได้รับข้อมูล (รองรับ Core v3.x.x)
void OnDataRecv(const esp_now_recv_info * info, const uint8_t *incomingData, int len) {
  memcpy(&myData, incomingData, sizeof(myData));
  
  // สลับสถานะไฟ LED บนบอร์ดทุกครั้งที่ได้รับสัญญาณจริง
  ledState = !ledState;
  digitalWrite(LED_PIN, ledState);

  // แสดงผลใน Serial Monitor
  Serial.print("ได้รับข้อมูลขนาด: ");
  Serial.print(len);
  Serial.println(" bytes");
  Serial.print("ข้อความ: ");
  Serial.println(myData.text);
  Serial.print("ตัวเลขที่นับได้: ");
  Serial.println(myData.counter);
  Serial.println("-----------------------");
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT); // ตั้งค่าขา LED เป็น Output
  
  WiFi.mode(WIFI_STA);

  // เริ่มต้นระบบ ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("เกิดข้อผิดพลาดในการเริ่มต้น ESP-NOW");
    return;
  }

  // ลงทะเบียนฟังก์ชันรอรับข้อมูล
  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("บอร์ดตัวรับพร้อมทำงาน รอรับสัญญาณ...");
}

void loop() {
  // ปล่อยว่างไว้ ระบบจะทำงานผ่าน OnDataRecv อัตโนมัติเมื่อมีข้อมูลเข้า
}
