import { COMMAND_MAX_AGE_MS } from "./config";
import type { Command, CommandStatus, Telemetry } from "./types";

export function isCommandFresh(cmd: Command | null, now: number): cmd is Command {
  return !!cmd && now - cmd.createdAt <= COMMAND_MAX_AGE_MS;
}

export function isAcknowledged(cmd: Command | null, t: Telemetry | null): boolean {
  return (
    !!cmd &&
    !!t &&
    t.commandId === cmd.id &&
    t.fanSpeed === cmd.fanSpeed &&
    t.light === cmd.light
  );
}

export function commandStatus(
  cmd: Command | null,
  t: Telemetry | null,
  now: number,
): CommandStatus {
  if (!cmd) return "none";
  if (isAcknowledged(cmd, t)) return "acknowledged";
  if (!isCommandFresh(cmd, now)) return "expired";
  return "pending";
}
