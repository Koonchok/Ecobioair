#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRutils.h>

const uint16_t kRecvPin = 23; // ย้ายตัวรับ IR Receiver มาต่อช่อง D23 แทน D15

IRrecv irrecv(kRecvPin, 1024, 50, true);
decode_results results;

void setup() {
  Serial.begin(115200);
  irrecv.enableIRIn(); 
  Serial.println("พร้อมทดสอบตัวรับที่ช่อง D23 แล้ว! กดรีโมทได้เลย...");
}

void loop() {
  if (irrecv.decode(&results)) {
    Serial.print("ยี่ห้อ (Protocol): ");
    Serial.println(typeToString(results.decode_type));
    
    Serial.print("รหัสฐาน 16 (Hex): ");
    Serial.println(resultToHexidecimal(&results));
    
    Serial.print("ความยาวข้อมูล: ");
    Serial.println(results.rawlen);
    Serial.println("-------------------------");

    irrecv.resume();
  }
}
