export type Telemetry = {
  device_id: string;
  pm1: number;
  pm25: number;
  pm10: number;
  fan: boolean;
  valid: boolean;
  commandId: string;
  rssi?: number;
  uptime?: number;
  /** เวลาที่ Server ได้รับข้อมูล (Unix ms) */
  timestamp: number;
};

export type Command = {
  id: string;
  fan: boolean;
  createdAt: number;
};

export type CommandStatus = "none" | "pending" | "acknowledged" | "expired";

export type DashboardResponse = {
  serverTime: number;
  online: boolean;
  telemetry: Telemetry | null;
  command: (Command & { status: CommandStatus }) | null;
  acknowledged: boolean;
};
