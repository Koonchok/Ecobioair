const int pirPin = 27;   // ขา OUT ของ HC-SR501 ต่อเข้า GPIO 27
const int ledPin = 2;    // ไฟ LED บนบอร์ด ESP32 (ส่วนใหญ่คือ GPIO 2)

int lastState = LOW;

void setup() {
  pinMode(pirPin, INPUT);
  pinMode(ledPin, OUTPUT);
  Serial.begin(115200);
  
  Serial.println("กำลังวอร์มเซนเซอร์ HC-SR501 ประมาณ 15-30 วินาที...");
  delay(15000); 
  Serial.println("พร้อมใช้งาน! ลองโบกมือหรือเดินผ่านหน้าเซนเซอร์");
}

void loop() {
  int motionState = digitalRead(pirPin);

  if (motionState == HIGH) {
    digitalWrite(ledPin, HIGH); // ไฟบนบอร์ดติด
    if (lastState == LOW) {
      Serial.println(">>> ตรวจพบการเคลื่อนไหว! (Motion Detected)");
      lastState = HIGH;
    }
  } else {
    digitalWrite(ledPin, LOW);  // ไฟบนบอร์ดดับ
    if (lastState == HIGH) {
      Serial.println("--- ไม่มีเคลื่อนไหว (Clear)");
      lastState = LOW;
    }
  }
  delay(100);
}
