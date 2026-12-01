# AirSense IoT --- PMS5003 + ESP32 + Next.js + Vercel

> โปรเจกต์ระบบตรวจวัดคุณภาพอากาศด้วย PMS5003 และ ESP32 พร้อม Dashboard
> ที่เข้าถึงผ่านอินเทอร์เน็ต และควบคุมอุปกรณ์จากหน้าเว็บได้สองทาง\
> เอกสารนี้เป็นแผนและคู่มือสำหรับนำไปพัฒนาต่อ
> ไม่ใช่การยืนยันว่าโค้ดทุกส่วนผ่านการทดสอบบนฮาร์ดแวร์จริงแล้ว

------------------------------------------------------------------------

## สารบัญ

-   [1. ภาพรวมโปรเจกต์](#1-ภาพรวมโปรเจกต์)
-   [2. ความสามารถที่ต้องการ](#2-ความสามารถที่ต้องการ)
-   [3. สถาปัตยกรรมระบบ](#3-สถาปัตยกรรมระบบ)
-   [4. เทคโนโลยี](#4-เทคโนโลยี)
-   [5. อุปกรณ์และการต่อวงจร](#5-อุปกรณ์และการต่อวงจร)
-   [6. โครงสร้างโปรเจกต์](#6-โครงสร้างโปรเจกต์)
-   [7. การเตรียม Next.js](#7-การเตรียม-nextjs)
-   [8. ตั้งค่า Upstash Redis](#8-ตั้งค่า-upstash-redis)
-   [9. Environment Variables](#9-environment-variables)
-   [10. ออกแบบ API](#10-ออกแบบ-api)
-   [11. รูปแบบข้อมูล JSON](#11-รูปแบบข้อมูล-json)
-   [12. ลำดับการทำงาน](#12-ลำดับการทำงาน)
-   [13. Firmware ของ ESP32](#13-firmware-ของ-esp32)
-   [14. Dashboard](#14-dashboard)
-   [15. Deploy บน Vercel](#15-deploy-บน-vercel)
-   [16. การทดสอบระบบ](#16-การทดสอบระบบ)
-   [17.
    ข้อจำกัดและสิ่งที่ต้องปรับก่อนใช้งานจริง](#17-ข้อจำกัดและสิ่งที่ต้องปรับก่อนใช้งานจริง)
-   [18. ปัญหาที่พบบ่อย](#18-ปัญหาที่พบบ่อย)
-   [19. แผนพัฒนาต่อ](#19-แผนพัฒนาต่อ)

------------------------------------------------------------------------

## 1. ภาพรวมโปรเจกต์

AirSense เป็นระบบ IoT สำหรับอ่านค่าฝุ่นจากเซนเซอร์ **PMS5003** ด้วย **ESP32**
แล้วส่งข้อมูลขึ้น Cloud เพื่อแสดงผลบนเว็บไซต์ที่พัฒนาด้วย **Next.js** และ Deploy บน
**Vercel**

ผู้ใช้สามารถเปิด Dashboard จากคอมพิวเตอร์หรือโทรศัพท์ที่ใดก็ได้ที่มีอินเทอร์เน็ต
ไม่จำเป็นต้องอยู่ใน Wi-Fi วงเดียวกับ ESP32

ระบบยังรองรับการส่งคำสั่งจากหน้าเว็บกลับไปยัง ESP32 เช่น เปิดหรือปิดพัดลมผ่าน Relay
และให้ ESP32 รายงานสถานะจริงกลับมา

### เป้าหมายหลัก

1.  อ่านค่า PM1.0, PM2.5 และ PM10 จาก PMS5003
2.  ส่งข้อมูลจาก ESP32 ไปยัง Next.js API ผ่าน HTTPS
3.  แสดงข้อมูลล่าสุดบน Dashboard
4.  สั่งเปิด/ปิด Relay จาก Dashboard
5.  ให้ ESP32 ส่งสถานะอุปกรณ์กลับมายืนยัน
6.  ไม่เก็บประวัติข้อมูลระยะยาว
7.  ใช้ Redis เป็นพื้นที่เก็บข้อมูลชั่วคราวระหว่าง Cloud Functions

> **หมายเหตุ:** "ไม่ใช้ Database ถาวร" ในโปรเจกต์นี้หมายถึงไม่ใช้
> MySQL/PostgreSQL เพื่อเก็บประวัติระยะยาว แต่ยังใช้ Upstash Redis เป็น Temporary
> Storage เพื่อแชร์สถานะระหว่าง API requests ซึ่งจำเป็นสำหรับสถาปัตยกรรม
> Serverless นี้

------------------------------------------------------------------------

## 2. ความสามารถที่ต้องการ

### Sensor Monitoring

-   แสดง PM1.0, PM2.5 และ PM10
-   แสดงสถานะ ESP32 Online/Offline
-   แสดงเวลาที่ได้รับข้อมูลล่าสุด
-   แสดงระดับคุณภาพอากาศจากค่า PM2.5 ตามเกณฑ์ที่กำหนดในแอป
-   อัปเดต Dashboard เป็นระยะ

### Device Control

-   ปุ่ม FAN ON และ FAN OFF
-   ส่งคำสั่งจากเว็บไซต์ไปเก็บไว้ใน Redis
-   ESP32 ตรวจสอบคำสั่งจาก Cloud
-   ESP32 ควบคุม Relay
-   ESP32 ส่งสถานะพัดลมและ Command ID กลับมายัง API
-   Dashboard แสดงผลเมื่อได้รับการยืนยันจากอุปกรณ์

### ขอบเขตเวอร์ชันแรก

-   อุปกรณ์หนึ่งชุด: `airsense-001`
-   เซนเซอร์ PMS5003 หนึ่งตัว
-   Relay หนึ่งช่อง
-   ไม่มีระบบเก็บกราฟย้อนหลังแบบถาวร
-   ไม่มีระบบจัดการผู้ใช้หลายบัญชี
-   ใช้ PIN สำหรับเข้า Dashboard ในเวอร์ชันเริ่มต้น

------------------------------------------------------------------------

## 3. สถาปัตยกรรมระบบ

``` text
                    INTERNET
                       |
          +------------+-------------+
          |                          |
          v                          v
     ESP32 Device                Web Browser
          |                          |
          | HTTPS                    | HTTPS
          v                          v
       Vercel: Next.js Application
          |
          +---- API: telemetry
          |
          +---- API: command
          |
          +---- API: dashboard
          |
          +---- API: login
          |
          v
      Upstash Redis
      (Temporary State)
```

### ทิศทางข้อมูล

**ESP32 → Cloud → Dashboard**

1.  PMS5003 ส่งข้อมูลผ่าน UART ให้ ESP32
2.  ESP32 อ่านค่า PM1.0, PM2.5 และ PM10
3.  ESP32 ส่ง JSON ไป `POST /api/device/telemetry`
4.  Next.js API ตรวจสอบ Device Token
5.  API บันทึกข้อมูลล่าสุดลง Redis พร้อม TTL
6.  Dashboard เรียก `GET /api/dashboard` เป็นระยะ
7.  หน้าเว็บแสดงข้อมูลล่าสุด

**Dashboard → Cloud → ESP32**

1.  ผู้ใช้กด FAN ON หรือ FAN OFF
2.  Browser ส่ง `POST /api/device/command`
3.  API ตรวจสอบ Session ของผู้ใช้
4.  API สร้าง Command ID และเก็บคำสั่งลง Redis
5.  ESP32 เรียก `GET /api/device/command` เป็นระยะ
6.  ESP32 ตรวจสอบ Command ID ว่าเป็นคำสั่งใหม่หรือไม่
7.  ESP32 เปลี่ยนสถานะ GPIO/Relay
8.  ESP32 ส่ง Telemetry พร้อมสถานะพัดลมและ Command ID กลับไป
9.  Dashboard อ่านข้อมูลและแสดงสถานะการยืนยัน

### ทำไม ESP32 ต้อง Polling?

ESP32 อยู่หลัง Router ที่บ้านและไม่ได้เปิด Public Port ให้ Cloud เชื่อมต่อเข้ามาโดยตรง
ดังนั้น ESP32 จะเป็นฝ่ายเริ่ม HTTPS Request ออกไปหา Vercel เอง

วิธีนี้ไม่ต้องทำ Port Forwarding และไม่ต้องให้ ESP32 มี Public IP

------------------------------------------------------------------------

## 4. เทคโนโลยี

  ส่วน                 เทคโนโลยี                 หน้าที่
  ------------------- ------------------------ ---------------------------
  Microcontroller     ESP32                    อ่าน Sensor และควบคุม Relay
  Sensor              PMS5003                  วัดฝุ่น PM
  Display             OLED SSD1306             แสดงค่าที่อุปกรณ์
  Firmware            Arduino C++              โปรแกรม ESP32
  Frontend            Next.js App Router       Dashboard
  API                 Next.js Route Handlers   รับข้อมูลและคำสั่ง
  Hosting             Vercel                   Deploy เว็บไซต์และ API
  Temporary Storage   Upstash Redis            เก็บข้อมูลล่าสุดและคำสั่ง
  Transport           HTTPS + JSON             รับส่งข้อมูล

### ทำไมไม่ใช้ WebSocket ในเวอร์ชันแรก?

การใช้ HTTP Polling ทำให้ระบบเริ่มต้นง่ายและเข้ากับ Vercel Functions ได้ดี
ไม่ต้องจัดการ Connection ที่เปิดค้างไว้

ข้อแลกเปลี่ยนคือมี Request เกิดขึ้นเป็นระยะ และมี Latency ตามรอบ Polling
ซึ่งเพียงพอสำหรับการแสดงค่าฝุ่นและควบคุมพัดลมทั่วไป

------------------------------------------------------------------------

## 5. อุปกรณ์และการต่อวงจร

### อุปกรณ์หลัก

-   ESP32 Dev Board
-   PMS5003
-   OLED SSD1306 I2C 128x64 (ถ้าต้องการแสดงผลที่ตัวอุปกรณ์)
-   Relay Module ที่เหมาะกับโหลด หรือ MOSFET Driver
-   พัดลม DC 12V (ถ้าจะทดลองควบคุมพัดลม)
-   Adapter 12V สำหรับพัดลม
-   สาย Jumper และ Breadboard ตามความเหมาะสม

### การต่อ PMS5003

  PMS5003   ESP32           หมายเหตุ
  --------- --------------- -----------------------------------
  TX        GPIO 16 (RX2)   ข้อมูลจาก Sensor เข้า ESP32
  RX        GPIO 17 (TX2)   คำสั่งจาก ESP32 ไป Sensor (ถ้าจำเป็น)
  GND       GND             Ground ร่วม
  VCC       ตามสเปกโมดูล     ตรวจสอบแรงดันก่อนจ่ายไฟ

Firmware ใช้ UART2:

``` cpp
Serial2.begin(9600, SERIAL_8N1, 16, 17);
```

### การต่อ OLED

  OLED   ESP32
  ------ -----------
  SDA    GPIO 21
  SCL    GPIO 22
  GND    GND
  VCC    ตามสเปกจอ

เริ่ม I2C ด้วย:

``` cpp
Wire.begin(21, 22);
```

### การต่อ Relay

  Relay Module   ESP32
  -------------- ----------------------
  IN             GPIO 26
  GND            GND
  VCC            ตามสเปก Relay Module

ตัวอย่าง Firmware ตั้งค่า Relay แบบ Active LOW:

``` cpp
#define RELAY_PIN 26
#define RELAY_ACTIVE_LOW true

void setFan(bool state) {
  digitalWrite(
    RELAY_PIN,
    RELAY_ACTIVE_LOW
      ? (state ? LOW : HIGH)
      : (state ? HIGH : LOW)
  );
}
```

> **ความปลอดภัย:** ห้ามต่อพัดลม 12V เข้ากับ GPIO ของ ESP32 โดยตรง ต้องใช้วงจร
> Driver เช่น Relay หรือ MOSFET ที่รองรับแรงดันและกระแสของพัดลม
> และใช้แหล่งจ่ายไฟที่เหมาะสม หากใช้ไฟบ้าน AC
> ควรให้ผู้มีความรู้ด้านไฟฟ้าติดตั้งในกล่องปิดที่มีฉนวนและระบบป้องกันที่ถูกต้อง

> ตรวจสอบชนิด Relay ว่า Active LOW หรือ Active HIGH ก่อนใช้งานจริง
> และทดสอบโดยยังไม่ต่อโหลดก่อนเสมอ

------------------------------------------------------------------------

## 6. โครงสร้างโปรเจกต์

โครงสร้างที่แนะนำ:

``` text
airsense/
├── app/
│   ├── api/
│   │   ├── auth/
│   │   │   └── login/
│   │   │       └── route.ts
│   │   ├── dashboard/
│   │   │   └── route.ts
│   │   └── device/
│   │       ├── telemetry/
│   │       │   └── route.ts
│   │       └── command/
│   │           └── route.ts
│   ├── globals.css
│   ├── layout.tsx
│   └── page.tsx
├── lib/
│   ├── auth.ts
│   └── redis.ts
├── firmware/
│   └── AirSense.ino
├── .env.local
├── .gitignore
├── package.json
└── README.md
```

------------------------------------------------------------------------

## 7. การเตรียม Next.js

สร้างโปรเจกต์:

``` bash
npx create-next-app@latest airsense
cd airsense
```

แนะนำให้เลือก:

-   TypeScript: Yes
-   ESLint: Yes
-   Tailwind CSS: Yes
-   App Router: Yes
-   Import Alias: `@/*`

ติดตั้ง Redis SDK:

``` bash
npm install @upstash/redis
```

ตรวจสอบว่าใช้ Node.js เวอร์ชัน LTS ที่ Next.js รุ่นที่เลือกสนับสนุน

------------------------------------------------------------------------

## 8. ตั้งค่า Upstash Redis

1.  เข้า [Upstash Console](https://console.upstash.com/)
2.  สมัครหรือเข้าสู่ระบบ
3.  สร้าง Redis Database
4.  เลือก Region ที่เหมาะสมและมี Latency ต่ำต่อ Vercel Function
5.  เปิดหน้ารายละเอียด Database
6.  คัดลอก REST URL และ REST Token
7.  นำไปใส่ Environment Variables

Redis ในระบบนี้ใช้เก็บสถานะชั่วคราว เช่น:

  Key                    ข้อมูล                        TTL ตัวอย่าง
  ---------------------- ------------------------- ------------
  `airsense:telemetry`   Sensor ล่าสุดและสถานะพัดลม        30 วินาที
  `airsense:command`     คำสั่งล่าสุดและ Command ID         30 วินาที

TTL คือ Time To Live เมื่อครบเวลาที่กำหนด Key จะหมดอายุโดยอัตโนมัติ

> TTL 30 วินาทีเป็นค่าเริ่มต้นสำหรับการทดลอง ต้องปรับตามช่วงเวลาส่งข้อมูลจริง
> หากอุปกรณ์ออฟไลน์เกิน TTL ข้อมูลล่าสุดจะหายไป ซึ่ง Dashboard ควรแสดงเป็น
> Offline/No Data

------------------------------------------------------------------------

## 9. Environment Variables

สร้าง `.env.local` ที่ Root ของโปรเจกต์:

``` env
UPSTASH_REDIS_REST_URL=https://YOUR-REDIS.upstash.io
UPSTASH_REDIS_REST_TOKEN=YOUR_UPSTASH_REST_TOKEN

DEVICE_TOKEN=GENERATE_A_LONG_RANDOM_SECRET

DASHBOARD_PIN=CHANGE_THIS_PIN
SESSION_SECRET=GENERATE_ANOTHER_LONG_RANDOM_SECRET
```

### คำอธิบาย

  Variable                     ใช้ทำอะไร
  ---------------------------- --------------------------------
  `UPSTASH_REDIS_REST_URL`     URL สำหรับเชื่อมต่อ Redis
  `UPSTASH_REDIS_REST_TOKEN`   Token สำหรับ Redis
  `DEVICE_TOKEN`               ยืนยันตัวตนของ ESP32
  `DASHBOARD_PIN`              PIN สำหรับเข้า Dashboard
  `SESSION_SECRET`             Secret สำหรับเซ็น Session Cookie

สร้าง Secret แบบสุ่มได้ด้วย:

``` bash
openssl rand -hex 32
```

สร้างคนละค่าให้ `DEVICE_TOKEN` และ `SESSION_SECRET`

### ข้อควรระวัง

-   ห้าม Commit `.env.local` ขึ้น GitHub
-   ห้ามใส่ Device Token ใน JavaScript ฝั่ง Browser
-   ห้ามตั้งชื่อ Secret ด้วย Prefix `NEXT_PUBLIC_`
-   เพิ่ม Environment Variables ชุดเดียวกันใน Vercel Project Settings
-   หลังเปลี่ยน Environment Variables ให้ Redeploy

------------------------------------------------------------------------

## 10. ออกแบบ API

### 10.1 Login

``` http
POST /api/auth/login
Content-Type: application/json
```

Request:

``` json
{
  "pin": "YOUR_DASHBOARD_PIN"
}
```

Response:

``` json
{
  "success": true
}
```

Server จะสร้าง HttpOnly Session Cookie เพื่อใช้ยืนยันการเรียก API จาก Dashboard

### 10.2 ESP32 ส่งข้อมูล Sensor

``` http
POST /api/device/telemetry
Authorization: Bearer YOUR_DEVICE_TOKEN
Content-Type: application/json
```

Request:

``` json
{
  "device_id": "airsense-001",
  "pm1": 8,
  "pm25": 15,
  "pm10": 24,
  "fan": false,
  "valid": true,
  "commandId": ""
}
```

Response:

``` json
{
  "success": true
}
```

API ควรตรวจสอบ Token, ชนิดข้อมูล, ช่วงค่าที่สมเหตุสมผล และบันทึกเวลาที่ Server
ได้รับข้อมูล

### 10.3 Dashboard ส่งคำสั่ง

``` http
POST /api/device/command
Content-Type: application/json
```

ต้องมี Session Cookie ที่ถูกต้อง

Request:

``` json
{
  "fan": true
}
```

Response:

``` json
{
  "success": true,
  "command": {
    "id": "GENERATED_COMMAND_ID",
    "fan": true,
    "createdAt": 1796140800000
  }
}
```

### 10.4 ESP32 ตรวจสอบคำสั่ง

``` http
GET /api/device/command
Authorization: Bearer YOUR_DEVICE_TOKEN
```

Response เมื่อมีคำสั่ง:

``` json
{
  "id": "GENERATED_COMMAND_ID",
  "fan": true,
  "createdAt": 1796140800000
}
```

Response เมื่อไม่มีคำสั่ง:

``` json
{
  "id": null,
  "fan": false
}
```

### 10.5 Dashboard อ่านสถานะล่าสุด

``` http
GET /api/dashboard
```

ต้องมี Session Cookie ที่ถูกต้อง

Response ตัวอย่าง:

``` json
{
  "telemetry": {
    "device_id": "airsense-001",
    "pm1": 8,
    "pm25": 15,
    "pm10": 24,
    "fan": true,
    "valid": true,
    "commandId": "GENERATED_COMMAND_ID",
    "timestamp": 1796140800000
  },
  "command": {
    "id": "GENERATED_COMMAND_ID",
    "fan": true
  },
  "acknowledged": true
}
```

`acknowledged` จะเป็น `true` เมื่อ ESP32 ส่ง Command ID เดียวกับคำสั่งล่าสุดกลับมา
พร้อมสถานะพัดลมที่ตรงกัน

------------------------------------------------------------------------

## 11. รูปแบบข้อมูล JSON

### Telemetry

  Field         Type      ความหมาย
  ------------- --------- -----------------------------------------
  `device_id`   string    รหัสอุปกรณ์
  `pm1`         number    PM1.0 (µg/m³)
  `pm25`        number    PM2.5 (µg/m³)
  `pm10`        number    PM10 (µg/m³)
  `fan`         boolean   สถานะพัดลมที่ ESP32 รายงาน
  `valid`       boolean   Sensor มีข้อมูลที่อ่านได้หรือไม่
  `commandId`   string    ID ของคำสั่งล่าสุดที่ ESP32 ประมวลผล
  `timestamp`   number    เวลาที่ Server รับข้อมูล (Unix milliseconds)

### Command

  Field         Type      ความหมาย
  ------------- --------- ------------------------
  `id`          string    รหัสคำสั่งไม่ซ้ำกัน
  `fan`         boolean   `true` เปิด, `false` ปิด
  `createdAt`   number    เวลาสร้างคำสั่ง

> ควรแยก "คำสั่งที่ส่งแล้ว" ออกจาก "สถานะที่อุปกรณ์ยืนยันแล้ว" เสมอ การตอบกลับ HTTP
> 200 จาก API หมายถึง Server รับคำสั่งแล้ว ไม่ได้หมายความว่าพัดลมเปิดจริง

------------------------------------------------------------------------

## 12. ลำดับการทำงาน

### การส่ง Sensor Data

``` text
PMS5003
   |
   v
ESP32 reads UART
   |
   v
Create JSON Telemetry
   |
   v
POST /api/device/telemetry
   |
   v
Vercel validates Device Token
   |
   v
Save latest telemetry in Redis
   |
   v
Dashboard polls /api/dashboard
   |
   v
Update UI
```

### การควบคุมพัดลม

``` text
User clicks FAN ON
   |
   v
POST /api/device/command
   |
   v
Verify Dashboard Session
   |
   v
Create Command ID
   |
   v
Save command in Redis
   |
   v
ESP32 polls GET /api/device/command
   |
   v
ESP32 checks Command ID
   |
   v
Set Relay GPIO
   |
   v
ESP32 sends telemetry with commandId
   |
   v
Dashboard sees acknowledged = true
```

### ค่า Polling เริ่มต้น

  งาน                   ช่วงเวลา
  ------------------- ---------
  อ่าน PMS5003            1 วินาที
  ส่ง Telemetry           2 วินาที
  ตรวจสอบ Command        1 วินาที
  Dashboard refresh      2 วินาที

ปรับช่วงเวลาได้ตามการใช้งานและข้อจำกัดของบริการ Cloud

------------------------------------------------------------------------

## 13. Firmware ของ ESP32

### Libraries ที่ต้องติดตั้ง

จาก Arduino IDE Library Manager:

-   Adafruit PM25 AQI Library
-   Adafruit GFX Library
-   Adafruit SSD1306
-   ArduinoJson

ส่วน `WiFi.h`, `WiFiClientSecure.h` และ `HTTPClient.h` มาพร้อม ESP32
Arduino Core

### Configuration ที่ต้องแก้

``` cpp
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

const char* API_BASE =
  "https://YOUR-PROJECT.vercel.app";

const char* DEVICE_TOKEN =
  "YOUR_LONG_RANDOM_DEVICE_TOKEN";
```

### Pin Mapping

``` cpp
#define PMS_RX 16
#define PMS_TX 17

#define RELAY_PIN 26

#define RELAY_ACTIVE_LOW true
```

### การอ่านค่า PMS5003

สำหรับค่าฝุ่นแบบ Environmental Concentration:

``` cpp
PM25_AQI_Data data;

if (aqi.read(&data)) {
  pm1 = data.pm10_env;
  pm25 = data.pm25_env;
  pm10 = data.pm100_env;
}
```

ตรวจสอบชื่อ Field กับ Library Version ที่ติดตั้ง
และตรวจสอบความหมายของค่าจากเอกสาร PMS5003 ด้วย

### การส่งข้อมูล

ESP32 ใช้ `HTTPClient` ส่ง JSON ไป:

``` text
POST https://YOUR-PROJECT.vercel.app/api/device/telemetry
```

### การรับคำสั่ง

ESP32 เรียก:

``` text
GET https://YOUR-PROJECT.vercel.app/api/device/command
```

เมื่อได้รับ Command ID ใหม่ จึงเปลี่ยนสถานะ Relay และเก็บ ID
ล่าสุดไว้ป้องกันการประมวลผลคำสั่งเดิมซ้ำ

### การส่งสถานะกลับ

ทุกครั้งที่ส่ง Telemetry ให้ส่ง:

-   ค่า PM1.0, PM2.5, PM10
-   สถานะพัดลมจริงที่ Firmware ควบคุมอยู่
-   `commandId` ล่าสุดที่ ESP32 ประมวลผล
-   สถานะ `valid` ของ Sensor

### เรื่อง TLS สำคัญมาก

ในตัวอย่างทดลองอาจพบโค้ด:

``` cpp
client.setInsecure();
```

คำสั่งนี้ปิดการตรวจสอบ Certificate ของ HTTPS ทำให้เสี่ยงต่อ Man-in-the-Middle
Attack

ก่อนใช้งานจริงควรติดตั้งและตรวจสอบ Root CA ที่เหมาะสม หรือใช้วิธี Certificate
Validation ที่รองรับการหมุนเวียน Certificate ของบริการปลายทาง ห้ามถือว่า
`setInsecure()` เป็นการตั้งค่าที่ปลอดภัยสำหรับ Production

------------------------------------------------------------------------

## 14. Dashboard

Dashboard ใช้ Next.js Client Component เพื่อ:

-   Login ด้วย PIN
-   Polling `GET /api/dashboard`
-   แสดง PM1.0 / PM2.5 / PM10
-   แสดง Online/Offline
-   แสดงเวลาที่อัปเดตล่าสุด
-   กด FAN ON / FAN OFF
-   แสดงสถานะรอการยืนยัน
-   แสดงสถานะที่ ESP32 รายงานกลับ

### การคำนวณ Online/Offline

ตัวอย่างแนวคิด:

``` ts
const online =
  telemetry !== null &&
  Date.now() - telemetry.timestamp < 15000;
```

ถ้าไม่มี Telemetry ใหม่เกิน 15 วินาที ให้แสดง Offline

### การแสดงสถานะพัดลม

ให้ใช้ `telemetry.fan` เป็นสถานะที่ ESP32 รายงาน ไม่ควรเปลี่ยนข้อความเป็น ON
ทันทีเมื่อผู้ใช้กดปุ่ม

ตัวอย่างสถานะ:

-   `Command sent` --- Server รับคำสั่งแล้ว
-   `Waiting for device confirmation` --- รอ ESP32
-   `Acknowledged` --- ESP32 รายงาน Command ID และสถานะตรงกัน
-   `Device offline` --- ไม่ได้รับ Telemetry ตามเวลาที่กำหนด

### กราฟย้อนหลัง

เวอร์ชันนี้เก็บเฉพาะค่าล่าสุดใน Redis จึงไม่มีประวัติย้อนหลังถาวร

หากต้องการกราฟแบบเรียลไทม์ สามารถเก็บจุดข้อมูลใน State ของ Browser
ระหว่างเปิดหน้าเว็บได้ แต่เมื่อ Refresh หรือปิดหน้าเว็บ ประวัติจะหายไป

------------------------------------------------------------------------

## 15. Deploy บน Vercel

1.  สร้าง Git Repository สำหรับโปรเจกต์
2.  Push Source Code ขึ้น GitHub
3.  เข้า [Vercel](https://vercel.com/)
4.  Import Git Repository
5.  เลือก Framework เป็น Next.js
6.  เพิ่ม Environment Variables ทั้งหมด
7.  Deploy
8.  คัดลอก Production URL
9.  ใส่ URL ใน Firmware ของ ESP32
10. Upload Firmware ใหม่

ตัวอย่าง:

``` cpp
const char* API_BASE =
  "https://airsense.vercel.app";
```

### Environment Variables บน Vercel

เพิ่มค่าต่อไปนี้ใน Project Settings → Environment Variables:

-   `UPSTASH_REDIS_REST_URL`
-   `UPSTASH_REDIS_REST_TOKEN`
-   `DEVICE_TOKEN`
-   `DASHBOARD_PIN`
-   `SESSION_SECRET`

กำหนดให้ครบทั้ง Environment ที่ต้องการใช้งาน เช่น Production และ Preview และ
Redeploy หลังเปลี่ยนค่า

> อย่าใช้ Preview Deployment กับอุปกรณ์จริงโดยไม่ตั้งค่า Secret แยกให้ถูกต้อง
> และควรจำกัดการเข้าถึง Preview Deployment

------------------------------------------------------------------------

## 16. การทดสอบระบบ

แนะนำให้ทดสอบเป็นขั้นตอน อย่าต่อโหลดพัดลมจริงตั้งแต่ครั้งแรก

### Phase 1: Sensor

-   [ ] ESP32 เปิดเครื่องได้
-   [ ] OLED ทำงานได้
-   [ ] PMS5003 เชื่อมต่อ UART ได้
-   [ ] Serial Monitor แสดงค่า PM1.0
-   [ ] Serial Monitor แสดงค่า PM2.5
-   [ ] Serial Monitor แสดงค่า PM10

### Phase 2: Cloud Telemetry

-   [ ] ESP32 เชื่อมต่อ Wi-Fi ได้
-   [ ] Vercel API ตอบกลับ HTTP 200
-   [ ] Device Token ถูกต้อง
-   [ ] Redis เก็บ Telemetry ได้
-   [ ] Dashboard อ่านข้อมูลได้
-   [ ] Dashboard แสดง Online/Offline ถูกต้อง

### Phase 3: Command

เริ่มทดสอบด้วย LED หรือวงจรทดลองแทน Relay/พัดลมก่อน

-   [ ] Dashboard Login ได้
-   [ ] กด FAN ON แล้ว API รับคำสั่ง
-   [ ] ESP32 ได้รับ Command ID
-   [ ] ESP32 เปลี่ยน GPIO ตามคำสั่ง
-   [ ] ESP32 ส่งสถานะกลับ
-   [ ] Dashboard แสดง Acknowledged
-   [ ] กด FAN OFF แล้วทำงานได้
-   [ ] คำสั่งเดิมไม่ถูกทำซ้ำโดยไม่จำเป็น

### Phase 4: Hardware

-   [ ] ตรวจสอบ Relay Active LOW/HIGH
-   [ ] ทดสอบ Relay โดยไม่มีโหลด
-   [ ] ตรวจสอบแรงดันและกระแสของโหลด
-   [ ] ทดสอบแหล่งจ่ายไฟแยก
-   [ ] ทดสอบการเปิด/ปิดพัดลม
-   [ ] ทดสอบกรณี Wi-Fi หลุด
-   [ ] ทดสอบกรณี Vercel ใช้งานไม่ได้

------------------------------------------------------------------------

## 17. ข้อจำกัดและสิ่งที่ต้องปรับก่อนใช้งานจริง

### 17.1 Redis ไม่ใช่ Database ถาวร

ข้อมูลมี TTL และจะหมดอายุ ไม่มีประวัติการวัดฝุ่นย้อนหลัง

### 17.2 Serverless ไม่ควรพึ่งตัวแปร Global

Vercel Function อาจทำงานคนละ Instance ในแต่ละ Request
ข้อมูลที่ต้องแชร์กันจึงต้องอยู่ใน Redis หรือระบบภายนอก

### 17.3 Polling มี Latency

หาก ESP32 ตรวจสอบคำสั่งทุก 1 วินาที ผู้ใช้อาจต้องรออย่างน้อยหนึ่งรอบ Polling
รวมถึงเวลาประมวลผลและส่ง Telemetry กลับ

### 17.4 คำสั่งอาจหมดอายุ

หากคำสั่งมี TTL 30 วินาที แต่ ESP32 ออฟไลน์เกินเวลานี้ คำสั่งจะหายไป

### 17.5 ต้องป้องกันคำสั่งเก่า

ควรออกแบบ Command ID, อายุคำสั่ง, การยืนยัน
และการจัดการคำสั่งที่ยังไม่ถูกประมวลผลให้ชัดเจน

สำหรับระบบที่ต้องการความน่าเชื่อถือสูง ควรใช้ Queue หรือ Command State Machine
ที่มีสถานะ เช่น:

``` text
PENDING
   |
   v
RECEIVED
   |
   v
EXECUTED
   |
   v
ACKNOWLEDGED
```

ควรมีการจัดการคำสั่งหมดอายุและคำสั่งที่ส่งซ้ำด้วย

### 17.6 การควบคุมโหลดต้องปลอดภัย

-   กำหนดสถานะเริ่มต้นของ Relay ให้ OFF
-   ตรวจสอบ Relay Active LOW/HIGH
-   ไม่ให้ GPIO จ่ายกระแสให้พัดลมโดยตรง
-   กำหนดพฤติกรรมเมื่อ Wi-Fi หลุด
-   พิจารณา Hardware Fail-safe
-   อย่าให้คำสั่งจากอินเทอร์เน็ตสามารถเปิดอุปกรณ์อันตรายโดยไม่มีข้อจำกัด

### 17.7 ความปลอดภัยของ API

ก่อนเปิดใช้งานจริงควรเพิ่ม:

-   Rate Limit สำหรับ Login และ API
-   ตรวจสอบ Origin/CSRF สำหรับ API ที่ใช้ Session Cookie
-   จำกัดขนาด Request Body
-   Validate ช่วงค่าตัวเลข
-   ตรวจสอบ Device ID
-   ใช้ HTTPS Certificate Validation บน ESP32
-   เก็บ Secret ใน Environment Variables เท่านั้น
-   แยก Device Token ต่ออุปกรณ์เมื่อเพิ่มหลายตัว
-   บันทึก Error ที่จำเป็นโดยไม่ Log Token หรือ PIN

### 17.8 การยืนยันพัดลม

การอ่านสถานะจากตัวแปร `fanState` ยืนยันได้เพียงว่า Firmware สั่ง Relay ไปแล้ว
ไม่ได้ยืนยันว่ามีพัดลมหมุนจริง

ถ้าต้องการยืนยันการทำงานจริง ต้องเพิ่ม Feedback เช่น Tachometer, Current Sensor
หรือ Limit/Status Sensor ตามชนิดอุปกรณ์

------------------------------------------------------------------------

## 18. ปัญหาที่พบบ่อย

### ESP32 ส่ง HTTP 401

ตรวจสอบ:

-   Device Token ใน Firmware
-   `DEVICE_TOKEN` ใน Vercel
-   ไม่มีช่องว่างเกินใน Token
-   Redeploy หลังเปลี่ยน Environment Variable

### ESP32 ส่ง HTTP 500

ตรวจสอบ:

-   Upstash URL และ Token
-   Vercel Function Logs
-   Redis Database ยังใช้งานได้
-   รูปแบบข้อมูล JSON ถูกต้อง

### Dashboard แสดง Offline

ตรวจสอบ:

-   ESP32 เชื่อม Wi-Fi หรือไม่
-   Telemetry API ได้ HTTP 200 หรือไม่
-   Redis มีข้อมูลหรือไม่
-   TTL หมดอายุหรือไม่
-   Timestamp ที่ Browser ได้รับถูกต้องหรือไม่

### กดปุ่มแล้ว ESP32 ไม่ทำงาน

ตรวจสอบ:

-   Dashboard Session ยังไม่หมดอายุ
-   API รับคำสั่งสำเร็จหรือไม่
-   Redis มี Command หรือไม่
-   ESP32 เรียก GET Command สำเร็จหรือไม่
-   Command ID เป็นค่าใหม่หรือไม่
-   Device Token ถูกต้องหรือไม่

### Relay ทำงานกลับด้าน

เปลี่ยน:

``` cpp
#define RELAY_ACTIVE_LOW true
```

เป็น:

``` cpp
#define RELAY_ACTIVE_LOW false
```

ทั้งนี้ควรตรวจสอบชนิด Relay และระดับสัญญาณจริงก่อนเปลี่ยน

### PMS5003 อ่านค่าไม่ได้

ตรวจสอบ:

-   TX/RX ต่อถูกฝั่ง
-   Baud Rate 9600
-   GND ร่วม
-   แหล่งจ่ายไฟตามสเปก
-   PMS5003 อยู่ในโหมดส่งข้อมูลที่ Library รองรับ
-   UART2 ไม่ถูกใช้ซ้ำกับอุปกรณ์อื่น

------------------------------------------------------------------------

## 19. แผนพัฒนาต่อ

### Version 1 --- Basic Monitoring

-   [ ] เชื่อม PMS5003 กับ ESP32
-   [ ] แสดงผล OLED
-   [ ] ส่งข้อมูลขึ้น Vercel
-   [ ] แสดงข้อมูลบน Dashboard

### Version 2 --- Remote Control

-   [ ] Login ด้วย PIN
-   [ ] ส่งคำสั่ง FAN ON/OFF
-   [ ] ESP32 Polling Command
-   [ ] ส่งสถานะกลับ
-   [ ] แสดง Command Acknowledgement

### Version 3 --- Reliability & Security

-   [ ] TLS Certificate Validation
-   [ ] API Rate Limiting
-   [ ] CSRF/Origin Protection
-   [ ] Command Expiration
-   [ ] Retry และ Acknowledgement ที่เชื่อถือได้
-   [ ] Offline Fail-safe

### Version 4 --- Advanced IoT

-   [ ] รองรับ ESP32 หลายตัว
-   [ ] แยก Device Token
-   [ ] แสดงกราฟย้อนหลัง
-   [ ] เพิ่ม Sensor ชนิดอื่น
-   [ ] ตั้งค่าเปิดพัดลมอัตโนมัติตามค่า PM2.5
-   [ ] เพิ่มระบบแจ้งเตือน

------------------------------------------------------------------------

## สรุป

AirSense ใช้ ESP32 เป็นอุปกรณ์ปลายทางสำหรับอ่านข้อมูลจาก PMS5003 และควบคุม Relay
ส่วน Next.js บน Vercel ทำหน้าที่เป็น Cloud API และ Dashboard โดยใช้ Upstash
Redis เป็นพื้นที่เก็บข้อมูลชั่วคราว

แนวทางนี้ช่วยให้:

-   เข้าถึงข้อมูลจากอินเทอร์เน็ตได้
-   ไม่ต้องเปิด Port ที่ Router บ้าน
-   ไม่ต้องมี Backend Server ที่เปิดทำงานตลอดเวลา
-   ไม่ต้องมี Database ถาวร
-   ควบคุม ESP32 จากหน้าเว็บไซต์ได้
-   รับสถานะตอบกลับจากอุปกรณ์ได้

**เป้าหมายสุดท้าย:** เปิดเว็บไซต์ AirSense จากมือถือที่ไหนก็ได้ ดูค่าฝุ่นที่บ้าน
และควบคุมอุปกรณ์ที่เชื่อมต่อกับ ESP32 ได้อย่างปลอดภัย
