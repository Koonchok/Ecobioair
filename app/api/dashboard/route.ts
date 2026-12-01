import { hasValidSession } from "@/lib/auth";
import { DEVICE_ID, ONLINE_WINDOW_MS, VIEWER_TTL_SECONDS } from "@/lib/config";
import { db, dbFailure, rowToCommand, rowToTelemetry, type DeviceStateRow } from "@/lib/db";
import { error, json } from "@/lib/http";
import { commandStatus } from "@/lib/state";
import type { DashboardResponse } from "@/lib/types";

export async function GET() {
  try {
    if (!(await hasValidSession())) return error(401, "Unauthorized");

    // 1 query: บันทึกว่ามีคนดูอยู่ (ให้ ESP32 ส่งถี่ขึ้น) แล้วคืนสถานะทั้งหมดกลับมา
    const now = Date.now();
    const { data, error: dbErr } = await db()
      .from("device_state")
      .update({ viewer_until: new Date(now + VIEWER_TTL_SECONDS * 1000).toISOString() })
      .eq("device_id", DEVICE_ID)
      .select()
      .maybeSingle<DeviceStateRow>();
    if (dbErr) return dbFailure("dashboard", dbErr);

    const telemetry = data ? rowToTelemetry(data) : null;
    const command = data ? rowToCommand(data) : null;
    // คำนวณ Online ด้วยเวลา Server (ไม่พึ่งนาฬิกาของ Browser)
    const online = !!telemetry && now - telemetry.timestamp < ONLINE_WINDOW_MS;
    const status = commandStatus(command, telemetry, now);

    const res: DashboardResponse = {
      serverTime: now,
      online,
      telemetry,
      command: command ? { ...command, status } : null,
      acknowledged: status === "acknowledged",
    };
    return json(res);
  } catch (e) {
    return dbFailure("dashboard", e);
  }
}
