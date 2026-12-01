import "server-only";
import { NextResponse } from "next/server";
import { createClient, type SupabaseClient } from "@supabase/supabase-js";
import type { Command, Telemetry } from "./types";

let client: SupabaseClient | null = null;

/**
 * Supabase client ฝั่ง Server เท่านั้น (ใช้ secret / service_role key ซึ่งข้าม RLS ได้)
 * ห้าม import ไฟล์นี้ใน Client Component — "server-only" จะทำให้ build error ถ้าเผลอ import
 */
export function db(): SupabaseClient {
  if (!client) {
    const url = process.env.SUPABASE_URL;
    const key = process.env.SUPABASE_SECRET_KEY;
    if (!url || !key) throw new Error("Missing SUPABASE_URL or SUPABASE_SECRET_KEY");
    client = createClient(url, key, {
      auth: { persistSession: false, autoRefreshToken: false },
    });
  }
  return client;
}

/** แถวในตาราง device_state */
export type DeviceStateRow = {
  device_id: string;
  pm1: number | null;
  pm25: number | null;
  pm10: number | null;
  fan: boolean;
  valid: boolean;
  ack_command_id: string;
  rssi: number | null;
  uptime_s: number | null;
  last_seen_at: string | null;
  command_id: string | null;
  command_fan: boolean | null;
  command_created_at: string | null;
  viewer_until: string | null;
};

const ms = (iso: string | null) => (iso ? new Date(iso).getTime() : 0);

export function rowToTelemetry(r: DeviceStateRow): Telemetry | null {
  if (!r.last_seen_at) return null;
  return {
    device_id: r.device_id,
    pm1: r.pm1 ?? 0,
    pm25: r.pm25 ?? 0,
    pm10: r.pm10 ?? 0,
    fan: r.fan,
    valid: r.valid,
    commandId: r.ack_command_id,
    rssi: r.rssi ?? undefined,
    uptime: r.uptime_s ?? undefined,
    timestamp: ms(r.last_seen_at),
  };
}

export function rowToCommand(r: DeviceStateRow): Command | null {
  if (!r.command_id || r.command_fan === null || !r.command_created_at) return null;
  return { id: r.command_id, fan: r.command_fan, createdAt: ms(r.command_created_at) };
}

export function isViewerActive(r: DeviceStateRow, now: number): boolean {
  return ms(r.viewer_until) > now;
}

// ---------- Error handling ----------

type DbErrorLike = { message?: string; code?: string; hint?: string | null; details?: string | null };

/** แปลง error จาก Supabase เป็นข้อความภาษาไทยที่บอกว่าต้องแก้อะไร */
export function explainDbError(e: unknown): string {
  const err = (e ?? {}) as DbErrorLike;
  const msg = `${err.message ?? e} ${err.details ?? ""}`;
  if (/Missing SUPABASE_URL|Missing SUPABASE_SECRET_KEY/.test(msg))
    return "ยังไม่ได้ตั้งค่า SUPABASE_URL หรือ SUPABASE_SECRET_KEY ใน .env.local (แก้แล้วต้องหยุดแล้วรัน npm run dev ใหม่)";
  const envMissing = /Missing environment variable (\w+)/.exec(msg);
  if (envMissing) return `ยังไม่ได้ตั้งค่า ${envMissing[1]} ใน .env.local (แก้แล้วต้องหยุดแล้วรัน npm run dev ใหม่)`;
  if (/invalid api key|jwt|apikey|unregistered api key/i.test(msg))
    return "SUPABASE_SECRET_KEY ไม่ถูกต้อง (ต้องเป็น Secret key หรือ service_role ไม่ใช่ anon/publishable)";
  if (err.code === "42501" || /permission denied/i.test(msg))
    return "ไม่มีสิทธิ์เข้าถึงตาราง ให้รัน supabase/schema.sql ล่าสุดอีกครั้ง (มีคำสั่ง GRANT) และตรวจว่าใช้ Secret key หรือ service_role ไม่ใช่ anon/publishable";
  if (err.code === "PGRST205" || err.code === "42P01" || /could not find the (table|function)/i.test(msg))
    return "ไม่พบตารางใน Supabase ยังไม่ได้รัน supabase/schema.sql ใน SQL Editor";
  if (/fetch failed|ENOTFOUND|ECONNREFUSED|Invalid URL|getaddrinfo/i.test(msg))
    return "เชื่อมต่อ SUPABASE_URL ไม่ได้ ตรวจสอบ URL (ต้องเป็น https://xxxx.supabase.co) และอินเทอร์เน็ต หรือโปรเจกต์ Supabase ถูก pause อยู่";
  return "ฐานข้อมูลมีปัญหา ดูรายละเอียดใน Terminal ที่รัน npm run dev (หรือ Vercel Logs)";
}

/** log รายละเอียด (ไม่มี key) ลง Terminal / Vercel Logs แล้วคืน response 500 ที่อ่านเข้าใจ */
export function dbFailure(context: string, e: unknown) {
  const err = (e ?? {}) as DbErrorLike;
  console.error(`[AirSense] ${context} failed:`, {
    message: err.message ?? String(e),
    code: err.code,
    hint: err.hint,
    details: err.details,
  });
  return NextResponse.json(
    { success: false, error: explainDbError(e) },
    { status: 500, headers: { "Cache-Control": "no-store" } },
  );
}
