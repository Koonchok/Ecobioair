// ค่าคงที่ของระบบ ปรับได้ที่ไฟล์นี้ที่เดียว

export const DEVICE_ID = "airsense-001";

/** ถ้าไม่ได้รับ telemetry เกินเวลานี้ ถือว่า Offline (คำนวณด้วยเวลาฝั่ง Server) */
export const ONLINE_WINDOW_MS = 45_000;

/** เวลาสูงสุดที่ข้อมูลจากบอร์ดห้องเรียนยังถือว่า Online */
export const CLASSROOM_ONLINE_WINDOW_MS = 45_000;

/** คำสั่งที่เก่ากว่านี้จะไม่ถูกส่งให้ ESP32 อีก (ป้องกันพัดลมเปิดเองตอนอุปกรณ์กลับมาออนไลน์) */
export const COMMAND_MAX_AGE_MS = 60_000;

/**
 * Adaptive polling: Server บอก ESP32 ว่าครั้งต่อไปให้ส่งเมื่อไร
 * - มีคนเปิด Dashboard อยู่ หรือมีคำสั่งค้าง -> ถี่
 * - ไม่มีใครดู -> ห่าง (ประหยัด request ของ Supabase / Vercel)
 */
export const DEVICE_POLL_FAST_MS = 2_000;
export const DEVICE_POLL_SLOW_MS = 15_000;

/** Dashboard ที่เปิดอยู่จะ "ประกาศตัว" ไว้นานเท่านี้ */
export const VIEWER_TTL_SECONDS = 20;

/** Dashboard refresh interval (ฝั่ง Browser) */
export const DASHBOARD_POLL_MS = 3_000;

/** Session cookie */
export const SESSION_COOKIE = "airsense_session";
export const SESSION_MAX_AGE_SECONDS = 12 * 60 * 60;

/** Login rate limit: ผิดได้กี่ครั้งต่อ IP ในช่วงเวลา */
export const LOGIN_MAX_FAILS = 5;
export const LOGIN_LOCK_SECONDS = 15 * 60;

/** ขนาด request body สูงสุด (bytes) */
export const MAX_BODY_BYTES = 1024;

/** ค่าฝุ่นที่ยอมรับ (PMS5003 วัดได้ประมาณ 0-500 µg/m³ เผื่อไว้ถึง 1000) */
export const PM_MAX = 1000;
