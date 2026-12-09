#include "DHT.h"

#define DHTPIN 22     // ขา DATA ต่อเข้า GPIO 22
#define DHTTYPE DHT11 // เปลี่ยนเป็น DHT22 หากใช้ตัวสีขาว

DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  Serial.println("เริ่มต้นอ่านค่าเซนเซอร์ DHT...");
  dht.begin();
}

void loop() {
  delay(2000); // รอ 2 วินาทีต่อการอ่าน 1 ครั้ง (ตามสเปกเซนเซอร์)

  float h = dht.readHumidity();    // อ่านค่าความชื้น (%)
  float t = dht.readTemperature(); // อ่านค่าอุณหภูมิ (องศาเซลเซียส)

  if (isnan(h) || isnan(t)) {
    Serial.println("อ่านค่าไม่สำเร็จ! กรุณาเช็กสายไฟหรือขาที่ต่อ");
    return;
  }

  Serial.print("ความชื้น: ");
  Serial.print(h);
  Serial.print(" %  |  อุณหภูมิ: ");
  Serial.print(t);
  Serial.println(" °C");
}
