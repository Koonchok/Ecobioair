const int lightDigitalPin = 26; // ขา DO ต่อเข้า GPIO 26
const int lightAnalogPin  = 34; // ขา AO ต่อเข้า GPIO 34 (ขาอ่านค่า Analog)

void setup() {
  pinMode(lightDigitalPin, INPUT);
  Serial.begin(115200);
  Serial.println("เริ่มทดสอบเซนเซอร์วัดแสง Photodiode...");
}

void loop() {
  int digitalVal = digitalRead(lightDigitalPin); // อ่านค่า 0 (สว่าง) หรือ 1 (มืด)
  int analogVal  = analogRead(lightAnalogPin);   // อ่านค่าความสว่าง 0 - 4095

  Serial.print("ค่า Analog: ");
  Serial.print(analogVal);
  Serial.print(" | สถานะแสง: ");

  // หมายเหตุ: โมดูลนี้ยิ่งสว่าง ค่า Analog จะยิ่งลดลง (เข้าใกล้ 0) และ DO จะเป็น LOW (0)
  if (digitalVal == LOW) {
    Serial.println("สว่าง (Bright)");
  } else {
    Serial.println("มืด (Dark)");
  }

  delay(500);
}
