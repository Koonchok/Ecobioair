import { hasValidSession } from "@/lib/auth";
import {
  CLASSROOM_ONLINE_WINDOW_MS,
  COMMAND_MAX_AGE_MS,
  DEVICE_ID,
  VIEWER_TTL_SECONDS,
} from "@/lib/config";
import {
  db,
  dbFailure,
  rowToClassroomCommand,
  rowToClassroomTelemetry,
  type DeviceStateRow,
} from "@/lib/db";
import { error, json, readJsonBody, sameOrigin } from "@/lib/http";
import type { ClassroomCommandStatus } from "@/lib/types";

export async function GET() {
  try {
    if (!(await hasValidSession())) return error(401, "Unauthorized");

    const now = Date.now();
    const { data, error: dbErr } = await db()
      .from("device_state")
      .update({ viewer_until: new Date(now + VIEWER_TTL_SECONDS * 1000).toISOString() })
      .eq("device_id", DEVICE_ID)
      .select()
      .maybeSingle<DeviceStateRow>();
    if (dbErr) return dbFailure("classroom", dbErr);

    const telemetry = data ? rowToClassroomTelemetry(data) : null;
    const online = !!telemetry && now - telemetry.timestamp < CLASSROOM_ONLINE_WINDOW_MS;
    const command = data ? rowToClassroomCommand(data) : null;
    let status: ClassroomCommandStatus = "none";
    if (command) {
      status =
        data?.classroom_ack_command_id === command.id
          ? "acknowledged"
          : now - command.createdAt > COMMAND_MAX_AGE_MS
            ? "expired"
            : "pending";
    }

    return json({
      serverTime: now,
      online,
      telemetry,
      command: command ? { ...command, status } : null,
    });
  } catch (e) {
    return dbFailure("classroom", e);
  }
}

export async function POST(req: Request) {
  try {
    if (!sameOrigin(req)) return error(403, "Bad origin");
    if (!(await hasValidSession())) return error(401, "Unauthorized");

    const body = (await readJsonBody(req)) as Record<string, unknown> | null;
    const applyTarget = body?.applyTarget;
    const targetAcTemp = body?.targetAcTemp;
    const irMode = body?.irMode;
    const lightLeft = body?.lightLeft;
    const lightRight = body?.lightRight;
    const applyLights = body?.applyLights;
    if (
      typeof body?.systemOff !== "boolean" ||
      typeof body.emergencyMode !== "boolean" ||
      typeof applyTarget !== "boolean" ||
      typeof targetAcTemp !== "number" ||
      !Number.isInteger(targetAcTemp) ||
      (targetAcTemp !== 0 && (targetAcTemp < 20 || targetAcTemp > 30)) ||
      typeof irMode !== "number" ||
      !Number.isInteger(irMode) ||
      irMode < 0 ||
      irMode > 3 ||
      typeof lightLeft !== "boolean" ||
      typeof lightRight !== "boolean" ||
      typeof applyLights !== "boolean" ||
      (applyTarget && (body.systemOff || body.emergencyMode || irMode !== 0))
    ) {
      return error(400, "Invalid classroom command");
    }

    const command = {
      id: crypto.randomUUID().replace(/-/g, "").slice(0, 16),
      systemOff: body.systemOff,
      emergencyMode: body.emergencyMode,
      applyTarget,
      targetAcTemp,
      irMode,
      lightLeft,
      lightRight,
      applyLights,
      createdAt: Date.now(),
    };
    const { error: dbErr } = await db()
      .from("device_state")
      .update({
        classroom_command_id: command.id,
        classroom_command_system_off: command.systemOff,
        classroom_command_emergency_mode: command.emergencyMode,
        classroom_command_apply_target: command.applyTarget,
        classroom_command_target_ac_temp: command.targetAcTemp,
        classroom_command_ir_mode: command.irMode,
        classroom_command_light_left: command.lightLeft,
        classroom_command_light_right: command.lightRight,
        classroom_command_apply_lights: command.applyLights,
        classroom_command_created_at: new Date(command.createdAt).toISOString(),
      })
      .eq("device_id", DEVICE_ID);
    if (dbErr) return dbFailure("classroom command", dbErr);

    return json({ success: true, command });
  } catch (e) {
    return dbFailure("classroom command", e);
  }
}
