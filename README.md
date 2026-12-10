# AirSense — PMS5003 + ESP32 + Next.js + Vercel

ระบบวัดฝุ่น PM1.0 / PM2.5 / PM10 ด้วย ESP32 + PMS5003 แสดงผลบน Dashboard (Next.js บน Vercel)
และปรับความเร็วพัดลมพร้อมควบคุมไฟจากหน้าเว็บ โดยใช้ Supabase (PostgreSQL) เก็บสถานะล่าสุด

แผนและคู่มือฉบับเต็มอยู่ที่ [docs/PLAN.md](docs/PLAN.md) (แผนเดิมใช้ Upstash Redis ตอนนี้เปลี่ยนเป็น Supabase แล้ว)
ไฟล์นี้สรุปวิธีใช้งานโค้ดจริงและจุดที่ต่างจากแผน

## โครงสร้าง

```text
app/
  api/auth/login/route.ts      POST  เข้าสู่ระบบด้วย PIN (มี rate limit)
  api/auth/logout/route.ts     POST  ออกจากระบบ
  api/dashboard/route.ts       GET   ข้อมูลล่าสุด + สถานะคำสั่ง (ต้องมี session)
  api/classroom/route.ts       GET/POST  สถานะและคำสั่งควบคุมห้องเรียน (ต้องมี session)
  api/device/telemetry/route.ts POST ESP32 ส่งค่า + ได้คำสั่งกลับใน response
  api/device/command/route.ts  POST  Dashboard ส่งคำสั่ง / GET ESP32 อ่านคำสั่ง (สำรอง)
  _components/                 Dashboard + Classroom + Login (Client Components)
lib/
  config.ts   ค่าตั้งทั้งหมด (polling, TTL, rate limit)
  auth.ts     Device token, PIN, session cookie (HMAC)
  db.ts       Supabase client (ฝั่ง Server เท่านั้น) + แปลงข้อมูลจากตาราง
  state.ts    ตรรกะ ack / หมดอายุคำสั่ง
  aqi.ts      ระดับคุณภาพอากาศจาก PM2.5
supabase/
  schema.sql  SQL สร้างตาราง วางใน Supabase SQL Editor
firmware/AirSense/
  AirSense.ino
  secrets.example.h  -> คัดลอกเป็น secrets.h
firmware/AutomaticClassroom/
  AutomaticClassroom.ino
firmware/AutomaticClassroomRushGateway/
  AutomaticClassroomRushGateway.ino
  secrets.example.h  -> คัดลอกเป็น secrets.h
```

## ตั้งค่า Supabase (ทำครั้งเดียว)

1. เข้า https://supabase.com/dashboard แล้วสมัคร/เข้าสู่ระบบ (ใช้บัญชี GitHub ได้)
2. กด **New project** ตั้งชื่อ เช่น `airsense` ตั้ง Database Password (จดไว้ แต่โค้ดไม่ได้ใช้)
   และเลือก Region **Southeast Asia (Singapore)** เพื่อให้เร็ว แล้วกด Create รอสักครู่
3. เมนูซ้าย **SQL Editor** > **New query** > คัดลอกทั้งไฟล์ [`supabase/schema.sql`](supabase/schema.sql) ไปวาง > กด **Run**
   ควรขึ้น `Success. No rows returned`
4. ตรวจสอบ: เมนู **Table Editor** จะเห็นตาราง `device_state` (มี 1 แถว `airsense-001`) และ `login_attempts`
5. หา URL: **Project Settings** (ไอคอนเฟือง) > **Data API** > คัดลอก **Project URL**
   (หรือกดปุ่ม **Connect** ด้านบนของหน้าโปรเจกต์) → ใส่เป็น `SUPABASE_URL`
6. หา Key: **Project Settings** > **API Keys** > ส่วน **Secret keys** > กดแสดงแล้วคัดลอก (ขึ้นต้นด้วย `sb_secret_`)
   → ใส่เป็น `SUPABASE_SECRET_KEY`
   - ถ้าหน้าของคุณมีแต่ `anon` กับ `service_role` ให้ใช้ **service_role** (อยู่ในแท็บ Legacy API Keys)
   - **ห้ามใช้ anon / publishable key** เพราะตารางเปิด RLS ไว้ key นั้นจะอ่านเขียนไม่ได้

> Secret key เข้าถึงฐานข้อมูลได้ทั้งหมด เก็บไว้ใน `.env.local` และ Vercel Environment Variables เท่านั้น
> ห้ามใส่ใน firmware, ห้ามตั้งชื่อด้วย `NEXT_PUBLIC_`, ห้าม commit ขึ้น GitHub

## เริ่มใช้งานเว็บ (เครื่องตัวเอง)

ต้องใช้ Node.js 20.9 ขึ้นไป (แนะนำ 22 LTS)

```bash
npm install
cp .env.example .env.local      # Windows: copy .env.example .env.local
# แก้ค่าใน .env.local (SUPABASE_URL, SUPABASE_SECRET_KEY, DEVICE_TOKEN, DASHBOARD_PIN, SESSION_SECRET)
npm run dev
```

เปิด http://localhost:3000 แล้วใส่ PIN

ทดสอบส่ง telemetry แทน ESP32 (PowerShell ใช้ `curl.exe`):

```bash
curl -X POST http://localhost:3000/api/device/telemetry \
  -H "Authorization: Bearer YOUR_DEVICE_TOKEN" \
  -H "Content-Type: application/json" \
  -d '{"device_id":"airsense-001","pm1":8,"pm25":15,"pm10":24,"fanSpeed":35,"light":false,"valid":true,"commandId":""}'
```

## Deploy บน Vercel

1. Push โปรเจกต์ขึ้น GitHub (ไฟล์ `.env.local` และ `secrets.h` ถูก ignore แล้ว)
2. Vercel > Import Project > Framework: Next.js
3. ใส่ Environment Variables 5 ตัวตาม `.env.example` (`SUPABASE_URL`, `SUPABASE_SECRET_KEY`, `DEVICE_TOKEN`, `DASHBOARD_PIN`, `SESSION_SECRET`) แล้ว Deploy
4. ใส่ Production URL ใน `secrets.h` ของ Gateway ที่นำไปใช้งาน

## Firmware

1. ติดตั้ง Libraries: Adafruit PM25 AQI Sensor, Adafruit GFX, Adafruit SSD1306, ArduinoJson (v7)
2. คัดลอก `secrets.example.h` เป็น `secrets.h` แล้วใส่ Wi-Fi, `API_BASE`, `DEVICE_TOKEN`, `ROOT_CA`
3. Board: ESP32 Dev Module แล้ว Upload
4. เปิด Serial Monitor 115200 ดู log

เปิดและอัปโหลดแต่ละบอร์ดจากโฟลเดอร์สเก็ตช์ของตัวเอง อย่าวางไฟล์ `.ino` จากคนละโฟลเดอร์ไว้รวมกัน เพราะ Arduino IDE จะรวมทุก `.ino` ในโฟลเดอร์เดียวเป็นโปรแกรมเดียว

การต่อวงจร: PMS5003 TX→GPIO16, RX→GPIO17 / OLED SDA→21, SCL→22 / อินพุต PWM ของโมดูลพัดลม→GPIO4 / อินพุตโมดูลไฟ→GPIO18

- ห้ามต่อมอเตอร์พัดลมเข้ากับ GPIO โดยตรง ให้ GPIO4 ต่อเข้าขาควบคุมของโมดูลที่รองรับ PWM เท่านั้น
- ตั้งค่า active-low ของโมดูลไฟได้ที่ `LIGHT_ACTIVE_LOW` ใน `AirSense.ino` (ค่าเริ่มต้น `false` คือ HIGH=เปิด)
- บอร์ด ESP32-WROOM/DevKit V1 ใช้ GPIO6 ไม่ได้ เพราะต่ออยู่กับ SPI flash ภายใน จึงใช้ GPIO18 สำหรับไฟแทน
- สไลเดอร์ปรับความเร็ว 0–100%; ค่า 0 คือหยุดพัดลม ค่า PWM ใช้ 25 kHz ปรับได้ที่ `FAN_PWM_FREQ_HZ`
- ก่อนใช้กับฐานข้อมูลเดิม ให้นำ `supabase/schema.sql` ไปรันซ้ำเพื่อเพิ่มคอลัมน์ความเร็วพัดลมและไฟ

### หน้าและบอร์ดห้องเรียน

- เปิด `/classroom` จากปุ่ม **ควบคุมห้องเรียน** บน Dashboard; ใช้ PIN/session เดียวกัน
- ก่อนใช้งานครั้งแรก ให้นำ `supabase/schema.sql` ไปรันซ้ำใน Supabase SQL Editor เพื่อเพิ่มคอลัมน์ห้องเรียน
- `AutomaticClassroomRushGateway/AutomaticClassroomRushGateway.ino` เป็น Gateway แยก: รับ ESP-NOW จากบอร์ดซ้าย แล้วส่ง telemetry/รับคำสั่งผ่าน API
- คัดลอก `firmware/AutomaticClassroomRushGateway/secrets.example.h` เป็น `secrets.h` ในโฟลเดอร์เดียวกัน แล้วใส่ Wi-Fi, `API_BASE` URL HTTPS สาธารณะ, `DEVICE_TOKEN` และ Root CA; ใช้ `localhost` ไม่ได้ เพราะ ESP32 เข้าถึง localhost บนคอมพิวเตอร์ไม่ได้
- ติดตั้ง ArduinoJson 7 และใช้ ESP32 Arduino core 3.x จากนั้นเปิดและอัปโหลด Gateway, `test_half_symtem_left_rush.ino` และ `test_half_symtem_right_rush.ino` ลงคนละบอร์ด
- ใช้ Wi-Fi 2.4 GHz ตั้ง channel เราเตอร์เป็น 1 ให้ตรงกับ `ESPNOW_WIFI_CHANNEL` ของบอร์ดห้องเรียน แล้วรอข้อความ `classroom ONLINE` ใน Serial Monitor
- ต้องให้ Gateway ส่ง telemetry ถึงเว็บที่ deploy สาธารณะ และตั้งค่า Supabase ตาม `.env` ของเว็บก่อน สถานะห้องเรียนบนหน้าเว็บจึงจะเป็น Online
- Gateway นี้ส่งเฉพาะข้อมูลห้องเรียน ค่า PM จึงไม่ valid; อย่าเปิด Gateway นี้กับ `AirSense.ino` พร้อมกัน เพราะใช้ `DEVICE_ID` เดียวกัน
- คำสั่งมีอายุ 60 วินาที; หน้าเว็บจะรายงานว่ายืนยันแล้วเมื่อบอร์ดฝั่งซ้าย echo command ID กลับมาใน telemetry

## สิ่งที่ปรับจากแผนเดิม (และเหตุผล)

| เรื่อง | แผนเดิม | ที่ทำจริง | เหตุผล |
|---|---|---|---|
| ที่เก็บข้อมูล | Upstash Redis | Supabase (PostgreSQL) ตารางเดียว 1 แถวต่ออุปกรณ์ | ดูข้อมูลผ่าน Table Editor ได้ง่าย ไม่ต้องเรียน Redis และ free tier ไม่จำกัดจำนวน API request |
| รับคำสั่งของ ESP32 | GET /api/device/command ทุก 1 วินาที + POST telemetry ทุก 2 วินาที | คำสั่งแนบมากับ response ของ POST telemetry (GET ยังมีไว้สำรอง) | ลด request ลงมาก ดูหัวข้อโควตาด้านล่าง |
| ความถี่ส่งข้อมูล | คงที่ | Server ตอบ `nextPollMs`: 2 วินาทีเมื่อมีคนเปิด Dashboard หรือมีคำสั่งค้าง, 15 วินาทีเมื่อไม่มีคนดู | ประหยัดโควตา แต่ยังตอบสนองไวตอนใช้งาน |
| TTL telemetry | 30 วินาที | ไม่มี TTL เก็บค่าล่าสุดไว้ในแถวเดิม แล้วคำนวณ Online จาก `last_seen_at` (45 วินาที) | ตอนอุปกรณ์หลุดยังเห็น "อัปเดตล่าสุดเมื่อ..." แทนที่จะเป็นหน้าว่าง |
| TTL คำสั่ง | 30 วินาที (คำสั่งหายเงียบ ๆ) | คำสั่งมีอายุ 60 วินาที (เช็กจาก `command_created_at`) หลังจากนั้น Server ไม่ส่งให้ ESP32 และ Dashboard แสดง "หมดอายุ" | ไม่ให้พัดลมเปิดเองเมื่ออุปกรณ์กลับมาออนไลน์ทีหลัง และผู้ใช้รู้ว่าคำสั่งไม่สำเร็จ |
| คำนวณ Online | ใช้ `Date.now()` ของ Browser | คำนวณที่ Server | นาฬิกามือถือ/คอมที่คลาดเคลื่อนทำให้แสดงผิดได้ |
| TLS บน ESP32 | ตัวอย่างใช้ `setInsecure()` | ค่าเริ่มต้นตรวจ certificate ด้วย `ROOT_CA` มีสวิตช์ `ALLOW_INSECURE_TLS` ไว้ทดลองเท่านั้น | ป้องกัน MITM |
| ความปลอดภัย API | อยู่ใน "แผนพัฒนาต่อ" | ทำแล้ว: rate limit login (ผิด 5 ครั้ง ล็อก 15 นาทีต่อ IP), ตรวจ Origin + SameSite=Strict cookie (CSRF), จำกัด body 1KB, validate ค่า, เทียบ token/PIN แบบ constant-time | ต้นทุนต่ำ ควรมีตั้งแต่แรก |
| Fail-safe | ยังไม่กำหนด | ESP32 ตั้งความเร็วพัดลมเป็น 0 ถ้าติดต่อ Server ไม่ได้ 30 นาที (ปรับ/ปิดได้) | ตามข้อ 17.6 |
| Dashboard refresh | ทุก 2 วินาที | ทุก 3 วินาที และหยุดเมื่อแท็บถูกซ่อน | ประหยัด request |
| Tailwind | แนะนำให้ใช้ | ใช้ CSS ธรรมดา (`app/globals.css`) | dependency น้อย ติดตั้งง่าย จะเปลี่ยนเป็น Tailwind ทีหลังได้ |

### โควตา Supabase / Vercel (ประมาณการ)

ทุก request ใช้ฐานข้อมูลแค่ 1 query (เช่น telemetry ใช้ `UPDATE ... RETURNING` ครั้งเดียวทั้งบันทึกค่าและอ่านคำสั่ง)

- **Supabase free tier** ไม่จำกัดจำนวน API request แต่จำกัดขนาดฐานข้อมูล (500 MB) และ egress (5 GB/เดือน)
  ระบบนี้มีข้อมูลแค่ 1 แถวต่ออุปกรณ์ และแต่ละ response เล็กมาก จึงใช้ไม่ถึง
- **Vercel Hobby** ให้ function invocations ฟรี 1M/เดือน แผนเดิม (GET ทุก 1 วิ + POST ทุก 2 วิ) ≈ 3.9M/เดือน เกินแน่นอน
  แบบที่ทำ: ไม่มีคนดู = 1 request ทุก 15 วิ ≈ 175K/เดือน บวกช่วงที่เปิด Dashboard (~3,000 request ต่อชั่วโมงที่เปิดดู)
- **โปรเจกต์ Supabase ฟรีจะถูกพัก (pause) ถ้าไม่มีการใช้งานราว 1 สัปดาห์** ถ้า ESP32 ส่งข้อมูลอยู่ตลอดก็ไม่ควรโดน
  แต่ถ้าปิดอุปกรณ์ไว้นาน ๆ ให้เข้าไปกด Restore ใน Supabase Dashboard
- ปรับความถี่ได้ที่ `DEVICE_POLL_SLOW_MS` / `DEVICE_POLL_FAST_MS` ใน `lib/config.ts`

### ข้อจำกัดที่ยังเหลือ

- ความเร็วพัดลมที่แสดงเป็นค่า PWM ที่ firmware สั่งโมดูล ไม่ได้ยืนยันรอบหมุนจริง (ไม่มี tachometer)
- ESP32 เก็บ `lastCommandId` ใน RAM ถ้ารีบูตภายใน 60 วินาทีหลังสั่ง จะทำคำสั่งล่าสุดซ้ำอีกครั้ง (ผลลัพธ์เหมือนเดิม)
- Root CA ของ Vercel อาจเปลี่ยนในอนาคต ถ้า ESP32 ขึ้น error TLS ให้ export Root CA ใหม่
- PIN เดียวใช้ร่วมกันทุกคน ไม่มีระบบผู้ใช้หลายบัญชี
- ยังไม่มีกราฟย้อนหลังถาวร (กราฟบนหน้าเว็บเก็บเฉพาะตอนเปิดหน้าอยู่)
