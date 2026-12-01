import { isDeviceAuthorized } from "@/lib/auth";
import { DEVICE_ID, DEVICE_POLL_FAST_MS, DEVICE_POLL_SLOW_MS, PM_MAX } from "@/lib/config";
import { db, dbFailure, isViewerActive, rowToCommand, rowToTelemetry, type DeviceStateRow } from "@/lib/db";
import { error, json, readJsonBody } from "@/lib/http";
import { isAcknowledged, isCommandFresh } from "@/lib/state";

function isPm(v: unknown): v is number {
  return typeof v === "number" && Number.isFinite(v) && v >= 0 && v <= PM_MAX;
}
const optInt = (v: unknown) => (typeof v === "number" && Number.isFinite(v) ? Math.round(v) : null);

/**
 * ESP32 ส่งค่าเซนเซอร์ + สถานะพัดลม แล้วได้ "คำสั่งล่าสุด" กลับไปใน response เดียวกัน
 * ใช้ฐานข้อมูลแค่ 1 query ต่อ request (UPDATE ... RETURNING)
 */
export async function POST(req: Request) {
  try {
    if (!isDeviceAuthorized(req)) return error(401, "Unauthorized");

    const b = (await readJsonBody(req)) as Record<string, unknown> | null;
    if (
      !b ||
      b.device_id !== DEVICE_ID ||
      !isPm(b.pm1) || !isPm(b.pm25) || !isPm(b.pm10) ||
      typeof b.fan !== "boolean" || typeof b.valid !== "boolean" ||
      (b.commandId !== undefined && (typeof b.commandId !== "string" || b.commandId.length > 64))
    ) {
      return error(400, "Invalid telemetry");
    }

    const { data, error: dbErr } = await db()
      .from("device_state")
      .update({
        pm1: Math.round(b.pm1),
        pm25: Math.round(b.pm25),
        pm10: Math.round(b.pm10),
        fan: b.fan,
        valid: b.valid,
        ack_command_id: (b.commandId as string | undefined) ?? "",
        rssi: optInt(b.rssi),
        uptime_s: optInt(b.uptime),
        last_seen_at: new Date().toISOString(),
      })
      .eq("device_id", DEVICE_ID)
      .select()
      .maybeSingle<DeviceStateRow>();

    if (dbErr) return dbFailure("telemetry", dbErr);
    if (!data) return error(500, "device_state row missing — run supabase/schema.sql");

    const now = Date.now();
    const command = rowToCommand(data);
    const fresh = isCommandFresh(command, now) ? command : null;
    const pending = !!fresh && !isAcknowledged(fresh, rowToTelemetry(data));

    return json({
      success: true,
      command: fresh
        ? { id: fresh.id, fan: fresh.fan, createdAt: fresh.createdAt }
        : { id: null, fan: false },
      nextPollMs: isViewerActive(data, now) || pending ? DEVICE_POLL_FAST_MS : DEVICE_POLL_SLOW_MS,
    });
  } catch (e) {
    return dbFailure("telemetry", e);
  }
}
