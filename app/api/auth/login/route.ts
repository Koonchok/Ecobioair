import { cookies } from "next/headers";
import { createSessionValue, isPinCorrect, sessionCookieOptions } from "@/lib/auth";
import { LOGIN_LOCK_SECONDS, LOGIN_MAX_FAILS, SESSION_COOKIE } from "@/lib/config";
import { db, dbFailure } from "@/lib/db";
import { clientIp, error, json, readJsonBody, sameOrigin } from "@/lib/http";

export async function POST(req: Request) {
  try {
    if (!sameOrigin(req)) return error(403, "Bad origin");

    const ip = clientIp(req);
    const { data: attempt, error: selErr } = await db()
      .from("login_attempts")
      .select("fails, last_fail_at")
      .eq("ip", ip)
      .maybeSingle();
    if (selErr) return dbFailure("login", selErr);

    const lockedUntil = attempt ? new Date(attempt.last_fail_at).getTime() + LOGIN_LOCK_SECONDS * 1000 : 0;
    if (attempt && attempt.fails >= LOGIN_MAX_FAILS && lockedUntil > Date.now()) {
      return error(429, "ลองผิดหลายครั้งเกินไป กรุณารอสักครู่แล้วลองใหม่");
    }

    const body = (await readJsonBody(req)) as { pin?: unknown } | null;
    const pin = typeof body?.pin === "string" ? body.pin : "";
    if (!pin || pin.length > 64 || !isPinCorrect(pin)) {
      const { error: rpcErr } = await db().rpc("register_login_failure", {
        p_ip: ip,
        p_window_seconds: LOGIN_LOCK_SECONDS,
      });
      if (rpcErr) return dbFailure("login", rpcErr);
      return error(401, "PIN ไม่ถูกต้อง");
    }

    if (attempt) await db().from("login_attempts").delete().eq("ip", ip);
    const store = await cookies();
    store.set(SESSION_COOKIE, createSessionValue(), sessionCookieOptions);
    return json({ success: true });
  } catch (e) {
    return dbFailure("login", e);
  }
}
