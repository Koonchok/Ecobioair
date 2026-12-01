// คัดลอกไฟล์นี้เป็น secrets.h (อยู่โฟลเดอร์เดียวกัน) แล้วใส่ค่าจริง
// secrets.h อยู่ใน .gitignore แล้ว ห้าม commit ขึ้น GitHub
#pragma once

#define WIFI_SSID     "YOUR_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// URL ของเว็บบน Vercel (ไม่มี / ปิดท้าย)
#define API_BASE      "https://YOUR-PROJECT.vercel.app"

// ต้องตรงกับ DEVICE_TOKEN ใน Vercel Environment Variables
#define DEVICE_TOKEN  "YOUR_LONG_RANDOM_DEVICE_TOKEN"

// Root CA ของโดเมน API_BASE (รูปแบบ PEM) ใช้ตรวจสอบ HTTPS certificate
// วิธีหา: เปิด API_BASE ใน Chrome > ไอคอนแม่กุญแจ > Certificate > แท็บ Details
//   > เลือก certificate บนสุดของ chain (Root) > Export แบบ Base64 (PEM)
//   แล้ววางทั้งหมดรวมบรรทัด BEGIN/END ด้านล่าง (วางได้หลายใบต่อกัน)
// ถ้า Root CA ไม่ตรง ESP32 จะเชื่อมต่อไม่ได้ (ดู Serial Monitor)
static const char ROOT_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
PASTE_ROOT_CA_HERE
-----END CERTIFICATE-----
)PEM";

// ตั้งเป็น 1 ชั่วคราวเฉพาะตอนทดลองเท่านั้น (ปิดการตรวจ certificate = เสี่ยง MITM)
#define ALLOW_INSECURE_TLS 0
