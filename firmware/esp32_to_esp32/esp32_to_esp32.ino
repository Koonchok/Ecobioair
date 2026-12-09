#include <esp_now.h>
#include <WiFi.h>

// MAC Address ของบอร์ดตัวรับ
uint8_t broadcastAddress[] = {0x1C, 0xC3, 0xAB, 0xC1, 0x1E, 0x9C};

typedef struct struct_message {
  char text[32];
  int counter;
} struct_message;

struct_message myData;
esp_now_peer_info_t peerInfo;

// แก้ไขพารามิเตอร์ตัวแรกให้รองรับ ESP32 Core เวอร์ชันล่าสุด
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  Serial.print("สถานะการส่งล่าสุด: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "ส่งสำเร็จ (Success)" : "ส่งล้มเหลว (Fail)");
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("เกิดข้อผิดพลาดในการเริ่มต้น ESP-NOW");
    return;
  }

  esp_now_register_send_cb(OnDataSent);

  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("เพิ่มบอร์ดตัวรับไม่สำเร็จ");
    return;
  }
}

int count = 0;

void loop() {
  strcpy(myData.text, "Hello from ESP32!");
  myData.counter = count++;

  esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *) &myData, sizeof(myData));
   
  if (result == ESP_OK) {
    Serial.println("กำลังส่งข้อมูล...");
  } else {
    Serial.println("เกิดข้อผิดพลาดในการส่ง");
  }
  
  delay(2000);
}
