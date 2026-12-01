import { NextResponse } from "next/server";
import { MAX_BODY_BYTES } from "./config";

export function json(data: unknown, status = 200) {
  return NextResponse.json(data, {
    status,
    headers: { "Cache-Control": "no-store" },
  });
}

export function error(status: number, message: string) {
  return json({ success: false, error: message }, status);
}

/** อ่าน JSON body พร้อมจำกัดขนาด คืน null ถ้าไม่ถูกต้อง */
export async function readJsonBody(req: Request): Promise<unknown | null> {
  const len = Number(req.headers.get("content-length") ?? "0");
  if (len > MAX_BODY_BYTES) return null;
  const text = await req.text();
  if (text.length > MAX_BODY_BYTES) return null;
  try {
    return JSON.parse(text);
  } catch {
    return null;
  }
}

/** IP ของผู้เรียก (Vercel ใส่ x-forwarded-for ให้) */
export function clientIp(req: Request): string {
  const xff = req.headers.get("x-forwarded-for");
  if (xff) return xff.split(",")[0].trim();
  return req.headers.get("x-real-ip") ?? "unknown";
}

/**
 * ป้องกัน CSRF สำหรับ API ที่ใช้ cookie: Origin ต้องเป็นโดเมนเดียวกับเว็บ
 * (ใช้คู่กับ SameSite=Strict cookie)
 */
export function sameOrigin(req: Request): boolean {
  const origin = req.headers.get("origin");
  if (!origin) return false;
  const host = req.headers.get("x-forwarded-host") ?? req.headers.get("host");
  try {
    return new URL(origin).host === host;
  } catch {
    return false;
  }
}
