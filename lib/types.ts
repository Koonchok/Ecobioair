export type Telemetry = {
  device_id: string;
  pm1: number;
  pm25: number;
  pm10: number;
  fanSpeed: number;
  light: boolean;
  valid: boolean;
  commandId: string;
  rssi?: number;
  uptime?: number;
  /** เวลาที่ Server ได้รับข้อมูล (Unix ms) */
  timestamp: number;
};

export type Command = {
  id: string;
  fanSpeed: number;
  light: boolean;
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

export type ClassroomTelemetry = {
  tempIn: number;
  ldrLeft: number;
  pirDetected: boolean;
  sensorError: boolean;
  acIsOn: boolean;
  systemOff: boolean;
  emergencyMode: boolean;
  irMode: number;
  timestamp: number;
};

export type ClassroomCommand = {
  id: string;
  systemOff: boolean;
  emergencyMode: boolean;
  applyTarget: boolean;
  targetAcTemp: number;
  irMode: number;
  lightLeft: boolean;
  lightRight: boolean;
  applyLights: boolean;
  createdAt: number;
};

export type ClassroomCommandStatus = "none" | "pending" | "acknowledged" | "expired";

export type ClassroomResponse = {
  serverTime: number;
  online: boolean;
  telemetry: ClassroomTelemetry | null;
  command: (ClassroomCommand & { status: ClassroomCommandStatus }) | null;
};
