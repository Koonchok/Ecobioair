"use client";

import Link from "next/link";
import { useCallback, useEffect, useRef, useState } from "react";
import { DASHBOARD_POLL_MS } from "@/lib/config";
import type { ClassroomCommandStatus, ClassroomResponse } from "@/lib/types";

type Settings = {
  systemOff: boolean;
  emergencyMode: boolean;
  targetAcTemp: number;
  irMode: number;
  lightLeft: boolean;
  lightRight: boolean;
};

const DEFAULT_SETTINGS: Settings = {
  systemOff: false,
  emergencyMode: false,
  targetAcTemp: 25,
  irMode: 0,
  lightLeft: false,
  lightRight: false,
};

const COMMAND_STATUS: Record<ClassroomCommandStatus, string> = {
  none: "ยังไม่มีคำสั่ง",
  pending: "ส่งคำสั่งแล้ว กำลังรอบอร์ดยืนยัน",
  acknowledged: "บอร์ดยืนยันคำสั่งแล้ว",
  expired: "คำสั่งหมดอายุ บอร์ดไม่ได้ยืนยันภายในเวลาที่กำหนด",
};

const IR_MODES = [
  { value: 0, label: "ปิด / บันทึกรหัส", detail: "หยุดเรียนรู้และบันทึกรหัส IR" },
  { value: 1, label: "ทดสอบรับสัญญาณ", detail: "รับสัญญาณรีโมทโดยไม่บันทึก" },
  { value: 2, label: "เรียนรู้ปุ่ม Power", detail: "กดปุ่ม Power บนรีโมทแอร์" },
  { value: 3, label: "เรียนรู้อุณหภูมิ", detail: "กดรีโมทเรียงจาก 20°C ถึง 30°C" },
];

export default function AutomaticClassroomRush() {
  const [data, setData] = useState<ClassroomResponse | null>(null);
  const [settings, setSettings] = useState(DEFAULT_SETTINGS);
  const [initialized, setInitialized] = useState(false);
  const [sending, setSending] = useState(false);
  const [errorMessage, setErrorMessage] = useState("");
  const timer = useRef<ReturnType<typeof setTimeout> | null>(null);

  const load = useCallback(async () => {
    try {
      const res = await fetch("/api/classroom", { cache: "no-store" });
      if (res.status === 401) {
        window.location.reload();
        return;
      }
      if (!res.ok) {
        const body = await res.json().catch(() => ({}));
        setErrorMessage(body.error ?? `โหลดข้อมูลไม่สำเร็จ (HTTP ${res.status})`);
        return;
      }
      const next: ClassroomResponse = await res.json();
      setData(next);
      setErrorMessage("");
      if (!initialized) {
        if (next.command) {
          setSettings({
            systemOff: next.command.systemOff,
            emergencyMode: next.command.emergencyMode,
            targetAcTemp: next.command.targetAcTemp,
            irMode: next.command.irMode,
            lightLeft: next.command.lightLeft,
            lightRight: next.command.lightRight,
          });
        }
        setInitialized(true);
      }
    } catch {
      setErrorMessage("โหลดข้อมูลไม่สำเร็จ กำลังลองใหม่...");
    }
  }, [initialized]);

  useEffect(() => {
    let stopped = false;
    const tick = async () => {
      if (stopped) return;
      if (document.visibilityState === "visible") await load();
      timer.current = setTimeout(tick, DASHBOARD_POLL_MS);
    };
    tick();
    const onVisibilityChange = () => {
      if (document.visibilityState === "visible") load();
    };
    document.addEventListener("visibilitychange", onVisibilityChange);
    return () => {
      stopped = true;
      if (timer.current) clearTimeout(timer.current);
      document.removeEventListener("visibilitychange", onVisibilityChange);
    };
  }, [load]);

  async function sendCommand(patch: Partial<Settings>, applyTarget = false) {
    const next = { ...settings, ...patch };
    setSending(true);
    setErrorMessage("");
    try {
      const res = await fetch("/api/classroom", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
          ...next,
          applyTarget,
          applyLights: applyTarget ? false : (patch.lightLeft !== undefined || patch.lightRight !== undefined),
        }),
      });
      if (res.status === 401) {
        window.location.reload();
        return;
      }
      if (!res.ok) {
        const body = await res.json().catch(() => ({}));
        setErrorMessage(body.error ?? `ส่งคำสั่งไม่สำเร็จ (HTTP ${res.status})`);
        return;
      }
      setSettings(next);
      await load();
    } catch {
      setErrorMessage("ส่งคำสั่งไม่สำเร็จ (เชื่อมต่อ Server ไม่ได้)");
    } finally {
      setSending(false);
    }
  }

  async function logout() {
    await fetch("/api/auth/logout", { method: "POST" });
    window.location.reload();
  }

  const telemetry = data?.telemetry ?? null;
  const online = data?.online ?? false;
  const command = data?.command ?? null;
  const controlsDisabled = sending || !online;
  const lightState =
    telemetry === null
      ? "--"
      : telemetry.ldrLeft <= 3750
        ? "สว่าง"
        : telemetry.ldrLeft >= 4050
          ? "มืด"
          : "กำลังเปลี่ยนระดับ";

  return (
    <>
      <header className="header">
        <div>
          <p className="muted small">Automatic Classroom Rush</p>
          <h1>ระบบจัดการห้องเรียนอัจฉริยะ</h1>
        </div>
        <div className="header-right">
          <span className={`badge ${online ? "online" : "offline"}`}>
            <span className="dot" /> {online ? "บอร์ด Online" : "บอร์ด Offline"}
          </span>
          <button className="btn ghost small" onClick={logout}>ออกจากระบบ</button>
        </div>
      </header>

      <nav className="classroom-nav">
        <Link className="btn ghost small" href="/">← กลับหน้า AirSense</Link>
        <span className="muted small">ข้อมูลและคำสั่งจากบอร์ดควบคุม ESP-NOW</span>
      </nav>

      {errorMessage && <p className="error" role="alert">{errorMessage}</p>}

      {!data ? (
        <section className="card muted">{errorMessage ? "" : "กำลังโหลดข้อมูลห้องเรียน..."}</section>
      ) : !telemetry ? (
        <section className="card classroom-empty">
          <h2>ยังไม่ได้รับข้อมูลจากบอร์ดห้องเรียน</h2>
          <p className="muted">
            ตรวจสอบไฟเลี้ยงและการเชื่อมต่อ ESP-NOW ระหว่างบอร์ด รวมถึงการตั้งค่า Wi-Fi channel ให้ตรงกัน
          </p>
        </section>
      ) : (
        <>
          <section className="classroom-stats">
            <Metric label="อุณหภูมิในห้อง" value={telemetry.sensorError ? "--" : `${telemetry.tempIn.toFixed(1)}°C`} />
            <Metric label="ตรวจพบการเคลื่อนไหว" value={telemetry.pirDetected ? "พบคน" : "ไม่พบคน"} />
            <Metric label="ระดับแสง (LDR)" value={lightState} detail={`${telemetry.ldrLeft} / 4095`} />
            <Metric label="เครื่องปรับอากาศ" value={telemetry.acIsOn ? "เปิดอยู่" : "ปิดอยู่"} />
            <Metric label="ระบบอัตโนมัติ" value={telemetry.systemOff ? "ปิดระบบ" : "ทำงาน"} />
            <Metric label="โหมดฉุกเฉิน" value={telemetry.emergencyMode ? "เปิด" : "ปิด"} />
          </section>

          <p className="muted small classroom-updated">
            {telemetry.sensorError && <span className="error">เซนเซอร์อุณหภูมิอ่านค่าไม่ได้ · </span>}
            อัปเดตล่าสุด {new Date(telemetry.timestamp).toLocaleString("th-TH")}
            {telemetry.irMode !== 0 && ` · IR learning mode ${telemetry.irMode}`}
          </p>
        </>
      )}

      <section className="card classroom-control">
        <div className="row">
          <div>
            <h2>ควบคุมระบบอัตโนมัติ</h2>
            <p className="muted small">คำสั่งจะถูกส่งต่อผ่านบอร์ดตัวกลางไปยัง ESP32 ฝั่งเซนเซอร์</p>
          </div>
          {command && (
            <span className={`badge ${command.status === "acknowledged" ? "online" : command.status === "pending" ? "on" : "offline"}`}>
              {COMMAND_STATUS[command.status]}
            </span>
          )}
        </div>

        <div className="device-section">
          <div>
            <h3>เครื่องปรับอากาศ</h3>
            <p className="muted small">สถานะจาก IR: {telemetry?.acIsOn ? "เปิดอยู่" : "ปิดอยู่"}</p>
          </div>
          <div className="quick-controls">
            <button
              className="btn danger"
              disabled={controlsDisabled || settings.systemOff || settings.emergencyMode || settings.irMode !== 0}
              onClick={() => sendCommand({ targetAcTemp: 0 }, true)}
            >
              ปิดแอร์
            </button>
            {[26, 25, 24].map((temp) => (
              <button
                key={temp}
                className={`btn ${settings.targetAcTemp === temp ? "primary" : ""}`}
                disabled={controlsDisabled || settings.systemOff || settings.emergencyMode || settings.irMode !== 0}
                onClick={() => sendCommand({ targetAcTemp: temp }, true)}
              >
                {temp}°C
              </button>
            ))}
          </div>
        </div>

        <div className="device-section">
          <div>
            <h3>ไฟในห้อง</h3>
            <p className="muted small">ควบคุมมอเตอร์/สวิตช์ไฟด้านซ้ายและด้านขวา</p>
          </div>
          <div className="light-controls">
            {([
              ["lightLeft", "ไฟด้านซ้าย", "ซ้าย"],
              ["lightRight", "ไฟด้านขวา", "ขวา"],
            ] as const).map(([key, label, short]) => (
              <div className="light-card" key={key}>
                <div>
                  <span className="light-icon" aria-hidden="true">●</span>
                  <strong>{label}</strong>
                </div>
                <button
                  className={`toggle ${settings[key] ? "active" : ""}`}
                  role="switch"
                  aria-checked={settings[key]}
                  aria-label={`${settings[key] ? "ปิด" : "เปิด"}${short}`}
                  disabled={controlsDisabled || settings.systemOff}
                  onClick={() =>
                    sendCommand(
                      key === "lightLeft"
                        ? { lightLeft: !settings.lightLeft }
                        : { lightRight: !settings.lightRight },
                    )
                  }
                >
                  <span />
                </button>
                <span className="muted small">{settings[key] ? "เปิด" : "ปิด"}</span>
              </div>
            ))}
          </div>
        </div>

        <div className="classroom-switches">
          <div className="classroom-setting">
            <div>
              <strong>ระบบอัตโนมัติ</strong>
              <p className="muted small">{settings.systemOff ? "ปิดระบบอยู่" : "ระบบทำงาน"}</p>
            </div>
            <button
              className={`btn ${settings.systemOff ? "" : "primary"}`}
              disabled={controlsDisabled}
              onClick={() => sendCommand({ systemOff: !settings.systemOff })}
            >
              {settings.systemOff ? "เปิดระบบ" : "ปิดระบบ"}
            </button>
          </div>
          <div className="classroom-setting">
            <div>
              <strong>โหมดฉุกเฉิน</strong>
              <p className="muted small">ส่งคำสั่งปิดแอร์ทันที</p>
            </div>
            <button
              className={`btn ${settings.emergencyMode ? "danger" : ""}`}
              disabled={controlsDisabled}
              onClick={() => sendCommand({ emergencyMode: !settings.emergencyMode })}
            >
              {settings.emergencyMode ? "ยกเลิกฉุกเฉิน" : "เปิดโหมดฉุกเฉิน"}
            </button>
          </div>
        </div>

        <div className="classroom-setting classroom-temperature">
          <div>
            <strong>อุณหภูมิแอร์เป้าหมาย</strong>
            <p className="muted small">เลือก 20–30°C; ค่า 0 ใช้สั่งปิดแอร์ · ทำงานเมื่อระบบปกติและ IR mode 0</p>
          </div>
          <div className="row">
            <select
              aria-label="อุณหภูมิเป้าหมาย"
              className="classroom-select"
              value={settings.targetAcTemp}
              onChange={(event) => setSettings({ ...settings, targetAcTemp: Number(event.target.value) })}
              disabled={controlsDisabled || settings.systemOff || settings.emergencyMode || settings.irMode !== 0}
            >
              <option value={0}>ปิดแอร์</option>
              {Array.from({ length: 11 }, (_, i) => i + 20).map((temp) => (
                <option key={temp} value={temp}>{temp}°C</option>
              ))}
            </select>
            <button
              className="btn primary"
              disabled={controlsDisabled || settings.systemOff || settings.emergencyMode || settings.irMode !== 0}
              onClick={() => sendCommand({ targetAcTemp: settings.targetAcTemp }, true)}
            >
              ส่งอุณหภูมิ
            </button>
          </div>
        </div>
      </section>

      <section className="card">
        <h2>ตั้งค่าเรียนรู้รีโมท IR</h2>
        <p className="muted small classroom-help">
          เลือกขั้นตอนแล้วทำตามคำแนะนำ กด “ปิด / บันทึกรหัส” เมื่อสอนรหัสครบแล้ว
        </p>
        <div className="ir-mode-grid">
          {IR_MODES.map((mode) => (
            <button
              key={mode.value}
              className={`ir-mode ${settings.irMode === mode.value ? "selected" : ""}`}
              disabled={controlsDisabled || settings.systemOff}
              onClick={() => sendCommand({ irMode: mode.value })}
            >
              <strong>{mode.label}</strong>
              <span className="muted small">{mode.detail}</span>
            </button>
          ))}
        </div>
      </section>

      {data && command && (
        <p className="muted small">
          คำสั่งล่าสุด: {command.targetAcTemp === 0 ? "ปิดแอร์" : `${command.targetAcTemp}°C`}
          {" · "}โหมด IR {command.irMode}
          {" · "}ระบบ {command.systemOff ? "ปิด" : "เปิด"}
          {" · "}ฉุกเฉิน {command.emergencyMode ? "เปิด" : "ปิด"}
          {" · "}ไฟซ้าย {command.lightLeft ? "เปิด" : "ปิด"}
          {" · "}ไฟขวา {command.lightRight ? "เปิด" : "ปิด"}
        </p>
      )}

      {!online && (
        <p className="muted small">
          บอร์ดออฟไลน์ ปุ่มควบคุมถูกปิดไว้เพื่อป้องกันคำสั่งค้าง ตรวจการเชื่อมต่อแล้วรอข้อมูลใหม่
        </p>
      )}
    </>
  );
}

function Metric({ label, value, detail }: { label: string; value: string; detail?: string }) {
  return (
    <div className="card classroom-metric">
      <p className="muted small">{label}</p>
      <p className="classroom-metric-value">{value}</p>
      {detail && <p className="muted small">{detail}</p>}
    </div>
  );
}
