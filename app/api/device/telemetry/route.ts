import { isDeviceAuthorized } from "@/lib/auth";
import {
  COMMAND_MAX_AGE_MS,
  DEVICE_ID,
  DEVICE_POLL_FAST_MS,
  DEVICE_POLL_SLOW_MS,
  PM_MAX,
} from "@/lib/config";
import {
  db,
  dbFailure,
  isViewerActive,
  rowToClassroomCommand,
  rowToCommand,
  rowToTelemetry,
  type DeviceStateRow,
} from "@/lib/db";
import { error, json, readJsonBody } from "@/lib/http";
import { isAcknowledged, isCommandFresh } from "@/lib/state";

function isPm(v: unknown): v is number {
  return typeof v === "number" && Number.isFinite(v) && v >= 0 && v <= PM_MAX;
}
const optInt = (v: unknown) => (typeof v === "number" && Number.isFinite(v) ? Math.round(v) : null);
const isClassroomAckId = (v: unknown): v is string =>
  typeof v === "string" && (v === "" || /^[0-9a-f]{1,16}$/i.test(v));

function isClassroomTelemetry(value: unknown): value is {
  online: boolean;
  tempIn: number;
  ldrLeft: number;
  pirDetected: boolean;
  sensorError: boolean;
  acIsOn: boolean;
  systemOff: boolean;
  emergencyMode: boolean;
  irMode: number;
  ackCommandId: string;
} {
  if (!value || typeof value !== "object") return false;
  const c = value as Record<string, unknown>;
  return (
    typeof c.online === "boolean" &&
    typeof c.tempIn === "number" && Number.isFinite(c.tempIn) && c.tempIn >= -40 && c.tempIn <= 80 &&
    typeof c.ldrLeft === "number" && Number.isInteger(c.ldrLeft) && c.ldrLeft >= 0 && c.ldrLeft <= 4095 &&
    typeof c.pirDetected === "boolean" &&
    typeof c.sensorError === "boolean" &&
    typeof c.acIsOn === "boolean" &&
    typeof c.systemOff === "boolean" &&
    typeof c.emergencyMode === "boolean" &&
    typeof c.irMode === "number" && Number.isInteger(c.irMode) && c.irMode >= 0 && c.irMode <= 3 &&
    isClassroomAckId(c.ackCommandId)
  );
}

/**
 * ESP32 ส่งค่าเซนเซอร์ + สถานะพัดลม/ไฟ แล้วได้ "คำสั่งล่าสุด" กลับใน response เดียวกัน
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
      typeof b.fanSpeed !== "number" ||
      !Number.isInteger(b.fanSpeed) ||
      b.fanSpeed < 0 ||
      b.fanSpeed > 100 ||
      typeof b.light !== "boolean" ||
      typeof b.valid !== "boolean" ||
      (b.commandId !== undefined && (typeof b.commandId !== "string" || b.commandId.length > 64)) ||
      (b.classroom !== undefined && !isClassroomTelemetry(b.classroom))
    ) {
      return error(400, "Invalid telemetry");
    }

    const update: Record<string, unknown> = {
      pm1: Math.round(b.pm1),
      pm25: Math.round(b.pm25),
      pm10: Math.round(b.pm10),
      fan_speed: b.fanSpeed,
      light: b.light,
      valid: b.valid,
      ack_command_id: (b.commandId as string | undefined) ?? "",
      rssi: optInt(b.rssi),
      uptime_s: optInt(b.uptime),
      last_seen_at: new Date().toISOString(),
    };
    if (b.classroom !== undefined && isClassroomTelemetry(b.classroom)) {
      update.classroom_temp_in = b.classroom.tempIn;
      update.classroom_ldr_left = b.classroom.ldrLeft;
      update.classroom_pir_detected = b.classroom.pirDetected;
      update.classroom_sensor_error = b.classroom.sensorError;
      update.classroom_ac_is_on = b.classroom.acIsOn;
      update.classroom_system_off = b.classroom.systemOff;
      update.classroom_emergency_mode = b.classroom.emergencyMode;
      update.classroom_ir_mode = b.classroom.irMode;
      update.classroom_ack_command_id = b.classroom.ackCommandId;
      if (b.classroom.online) update.classroom_seen_at = new Date().toISOString();
    }

    const { data, error: dbErr } = await db()
      .from("device_state")
      .update(update)
      .eq("device_id", DEVICE_ID)
      .select()
      .maybeSingle<DeviceStateRow>();

    if (dbErr) return dbFailure("telemetry", dbErr);
    if (!data) return error(500, "device_state row missing — run supabase/schema.sql");

    const now = Date.now();
    const command = rowToCommand(data);
    const classroomCommand = rowToClassroomCommand(data);
    const fresh = isCommandFresh(command, now) ? command : null;
    const pending = !!fresh && !isAcknowledged(fresh, rowToTelemetry(data));
    const freshClassroomCommand =
      classroomCommand && now - classroomCommand.createdAt <= COMMAND_MAX_AGE_MS ? classroomCommand : null;
    const classroomPending =
      !!freshClassroomCommand && data.classroom_ack_command_id !== freshClassroomCommand.id;

    return json({
      success: true,
      command: fresh
        ? {
            id: fresh.id,
            fanSpeed: fresh.fanSpeed,
            light: fresh.light,
            createdAt: fresh.createdAt,
          }
        : { id: null, fanSpeed: 0, light: false },
      classroomCommand: freshClassroomCommand
        ? {
            id: freshClassroomCommand.id,
            systemOff: freshClassroomCommand.systemOff,
            emergencyMode: freshClassroomCommand.emergencyMode,
            applyTarget: freshClassroomCommand.applyTarget,
            targetAcTemp: freshClassroomCommand.targetAcTemp,
            irMode: freshClassroomCommand.irMode,
            applyLights: freshClassroomCommand.applyLights,
            lightLeft: freshClassroomCommand.lightLeft,
            lightRight: freshClassroomCommand.lightRight,
          }
        : null,
      nextPollMs: isViewerActive(data, now) || pending || classroomPending
        ? DEVICE_POLL_FAST_MS
        : DEVICE_POLL_SLOW_MS,
    });
  } catch (e) {
    return dbFailure("telemetry", e);
  }
}
