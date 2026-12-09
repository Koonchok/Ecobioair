import { hasValidSession, isDeviceAuthorized } from "@/lib/auth";
import { DEVICE_ID } from "@/lib/config";
import { db, dbFailure, rowToCommand, type DeviceStateRow } from "@/lib/db";
import { error, json, readJsonBody, sameOrigin } from "@/lib/http";
import { isCommandFresh } from "@/lib/state";
import type { Command } from "@/lib/types";

/**
 * ESP32 อ่านคำสั่งล่าสุด (สำรองไว้ตามแผนเดิม firmware ใช้คำสั่งที่แนบมากับ
 * response ของ /api/device/telemetry แทน เพื่อลดจำนวน request)
 */
export async function GET(req: Request) {
  try {
    if (!isDeviceAuthorized(req)) return error(401, "Unauthorized");
    const { data, error: dbErr } = await db()
      .from("device_state")
      .select("*")
      .eq("device_id", DEVICE_ID)
      .maybeSingle<DeviceStateRow>();
    if (dbErr) return dbFailure("command GET", dbErr);
    const cmd = data ? rowToCommand(data) : null;
    if (!isCommandFresh(cmd, Date.now())) return json({ id: null, fanSpeed: 0, light: false });
    return json({
      id: cmd.id,
      fanSpeed: cmd.fanSpeed,
      light: cmd.light,
      createdAt: cmd.createdAt,
    });
  } catch (e) {
    return dbFailure("command GET", e);
  }
}

/** Dashboard ส่งความเร็วพัดลมและสถานะไฟ */
export async function POST(req: Request) {
  try {
    if (!sameOrigin(req)) return error(403, "Bad origin");
    if (!(await hasValidSession())) return error(401, "Unauthorized");

    const body = (await readJsonBody(req)) as { fanSpeed?: unknown; light?: unknown } | null;
    if (
      typeof body?.fanSpeed !== "number" ||
      !Number.isInteger(body.fanSpeed) ||
      body.fanSpeed < 0 ||
      body.fanSpeed > 100 ||
      typeof body.light !== "boolean"
    ) {
      return error(400, "fanSpeed must be an integer from 0 to 100 and light must be boolean");
    }

    const command: Command = {
      id: crypto.randomUUID().replace(/-/g, "").slice(0, 16),
      fanSpeed: body.fanSpeed,
      light: body.light,
      createdAt: Date.now(),
    };
    const { error: dbErr } = await db()
      .from("device_state")
      .update({
        command_id: command.id,
        command_fan_speed: command.fanSpeed,
        command_light: command.light,
        command_created_at: new Date(command.createdAt).toISOString(),
      })
      .eq("device_id", DEVICE_ID);
    if (dbErr) return dbFailure("command POST", dbErr);
    return json({ success: true, command });
  } catch (e) {
    return dbFailure("command POST", e);
  }
}
