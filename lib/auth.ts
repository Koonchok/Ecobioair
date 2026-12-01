import { createHash, createHmac, timingSafeEqual } from "node:crypto";
import { cookies } from "next/headers";
import { SESSION_COOKIE, SESSION_MAX_AGE_SECONDS } from "./config";

function requireEnv(name: string): string {
  const v = process.env[name];
  if (!v) throw new Error(`Missing environment variable ${name}`);
  return v;
}

/** เปรียบเทียบ string แบบ constant-time (hash ก่อนเพื่อให้ความยาวเท่ากัน) */
export function safeEqual(a: string, b: string): boolean {
  const ha = createHash("sha256").update(a).digest();
  const hb = createHash("sha256").update(b).digest();
  return timingSafeEqual(ha, hb);
}

// ---------- Device token ----------

export function isDeviceAuthorized(req: Request): boolean {
  const header = req.headers.get("authorization") ?? "";
  const m = /^Bearer\s+(.+)$/i.exec(header.trim());
  if (!m) return false;
  return safeEqual(m[1].trim(), requireEnv("DEVICE_TOKEN"));
}

// ---------- Dashboard PIN ----------

export function isPinCorrect(pin: string): boolean {
  return safeEqual(pin, requireEnv("DASHBOARD_PIN"));
}

// ---------- Session cookie (HMAC signed, stateless) ----------
// รูปแบบ: <expiresAtMs>.<hmac-hex>

function sign(payload: string): string {
  return createHmac("sha256", requireEnv("SESSION_SECRET"))
    .update(payload)
    .digest("hex");
}

export function createSessionValue(): string {
  const exp = String(Date.now() + SESSION_MAX_AGE_SECONDS * 1000);
  return `${exp}.${sign(exp)}`;
}

export function isSessionValueValid(value: string | undefined): boolean {
  if (!value) return false;
  const dot = value.indexOf(".");
  if (dot < 1) return false;
  const exp = value.slice(0, dot);
  const sig = value.slice(dot + 1);
  if (!/^\d+$/.test(exp) || Number(exp) < Date.now()) return false;
  return safeEqual(sig, sign(exp));
}

export async function hasValidSession(): Promise<boolean> {
  const store = await cookies();
  return isSessionValueValid(store.get(SESSION_COOKIE)?.value);
}

export const sessionCookieOptions = {
  httpOnly: true,
  secure: process.env.NODE_ENV === "production",
  sameSite: "strict" as const,
  path: "/",
  maxAge: SESSION_MAX_AGE_SECONDS,
};
