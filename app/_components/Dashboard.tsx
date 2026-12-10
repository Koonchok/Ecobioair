"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import Link from "next/link";
import { aqiFromPm25, AQI_LEVELS } from "@/lib/aqi";
import { DASHBOARD_POLL_MS } from "@/lib/config";
import type { CommandStatus, DashboardResponse } from "@/lib/types";
import "../skibidi.css";

const HISTORY_POINTS = 120; // เก็บกราฟในหน่วยความจำของ Browser เท่านั้น

// คำกวนๆ ตามระดับคุณภาพอากาศ (ลำดับเดียวกับ AQI_LEVELS ถ้ามีมากกว่านี้จะใช้ตัวสุดท้าย)
const SKIBI_CAPTIONS = [
  "sigma มาก อากาศสะอาดสุดๆ 🗿",
  "ok ไม่เลว ยังไม่ skibidi",
  "เริ่ม mid แล้วนะ 😐",
  "ฝุ่นเริ่มเข้า toilet แล้ว 🚽",
  "ฝุ่นแรงมาก fanum tax ปอดเธอ 💀",
  "ไม่ไหวแล้ว skibidi เต็มห้อง 🚽🚽🚽",
];

const TICKER = "🚽 SKIBIDI AIR 🚽 ฝุ่นอย่ามายุ่ง 🚽 SIGMA FILTER 🚽 PM2.5 ติดลบ aura 🚽 พัดลมเดือด 🚽 ";

function formatAgo(ms: number): string {
  const s = Math.max(0, Math.round(ms / 1000));
  if (s < 60) return `${s} วินาทีที่แล้ว`;
  const m = Math.round(s / 60);
  if (m < 60) return `${m} นาทีที่แล้ว`;
  const h = Math.round(m / 60);
  if (h < 48) return `${h} ชั่วโมงที่แล้ว`;
  return `${Math.round(h / 24)} วันที่แล้ว`;
}

const STATUS_TEXT: Record<CommandStatus, string> = {
  none: "ยังไม่มีคำสั่ง",
  pending: "ส่งคำสั่งแล้ว รออุปกรณ์ยืนยัน...",
  acknowledged: "อุปกรณ์ยืนยันแล้ว ✅ ตัวมันเอง",
  expired: "คำสั่งหมดอายุ (อุปกรณ์ไม่ได้รับภายในเวลาที่กำหนด)",
};

export default function Dashboard() {
  const [data, setData] = useState<DashboardResponse | null>(null);
  const [err, setErr] = useState("");
  const [sending, setSending] = useState(false);
  const [fanSpeed, setFanSpeed] = useState(0);
  const [history, setHistory] = useState<{ t: number; v: number }[]>([]);
  const lastTs = useRef(0);
  const controlsInitialized = useRef(false);
  const timer = useRef<ReturnType<typeof setTimeout> | null>(null);

  const load = useCallback(async () => {
    try {
      const res = await fetch("/api/dashboard", { cache: "no-store" });
      if (res.status === 401) {
        window.location.reload();
        return;
      }
      if (!res.ok) {
        const body = await res.json().catch(() => ({}));
        setErr(body.error ?? `โหลดข้อมูลไม่สำเร็จ (HTTP ${res.status})`);
        return;
      }
      const d: DashboardResponse = await res.json();
      setData(d);
      setErr("");
      const t = d.telemetry;
      if (t && !controlsInitialized.current) {
        const reportedFanSpeed =
          typeof t.fanSpeed === "number" && Number.isFinite(t.fanSpeed) ? t.fanSpeed : 0;
        setFanSpeed(Math.min(100, Math.max(0, Math.round(reportedFanSpeed))));
        controlsInitialized.current = true;
      }
      if (t && t.valid && t.timestamp !== lastTs.current) {
        lastTs.current = t.timestamp;
        setHistory((h) => [...h, { t: t.timestamp, v: t.pm25 }].slice(-HISTORY_POINTS));
      }
    } catch {
      setErr("โหลดข้อมูลไม่สำเร็จ กำลังลองใหม่...");
    }
  }, []);

  // Polling เฉพาะตอนแท็บเปิดอยู่ (ประหยัด request)
  useEffect(() => {
    let stopped = false;
    const tick = async () => {
      if (stopped) return;
      if (document.visibilityState === "visible") await load();
      timer.current = setTimeout(tick, DASHBOARD_POLL_MS);
    };
    tick();
    const onVis = () => {
      if (document.visibilityState === "visible") load();
    };
    document.addEventListener("visibilitychange", onVis);
    return () => {
      stopped = true;
      if (timer.current) clearTimeout(timer.current);
      document.removeEventListener("visibilitychange", onVis);
    };
  }, [load]);

  async function sendDeviceCommand(nextFanSpeed: number, nextLight: boolean) {
    setSending(true);
    setErr("");
    try {
      const res = await fetch("/api/device/command", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ fanSpeed: nextFanSpeed, light: nextLight }),
      });
      if (res.status === 401) window.location.reload();
      if (!res.ok) {
        const body = await res.json().catch(() => ({}));
        setErr(body.error ?? `ส่งคำสั่งไม่สำเร็จ (HTTP ${res.status})`);
        return;
      }
      setFanSpeed(nextFanSpeed);
      await load();
    } catch {
      setErr("ส่งคำสั่งไม่สำเร็จ (เชื่อมต่อ Server ไม่ได้)");
    } finally {
      setSending(false);
    }
  }

  async function logout() {
    await fetch("/api/auth/logout", { method: "POST" });
    window.location.reload();
  }

  const t = data?.telemetry ?? null;
  const online = data?.online ?? false;
  const level = t && t.valid ? aqiFromPm25(t.pm25) : null;
  const levelIdx = level ? Math.max(0, AQI_LEVELS.findIndex((l) => l.label === level.label)) : 0;
  const caption = SKIBI_CAPTIONS[Math.min(levelIdx, SKIBI_CAPTIONS.length - 1)];
  const bad = levelIdx >= 3;
  const cmd = data?.command ?? null;

  return (
    <div className="skibi">
      <div className="ticker" aria-hidden="true">
        <div className="ticker-track">{TICKER.repeat(8)}</div>
      </div>

      <header className="header">
        <div>
          <h1>AirSense 🚽</h1>
          <p className="muted">{t?.device_id ?? "airsense-001"}</p>
        </div>
        <div className="header-right">
          <Link className="btn ghost small" href="/classroom">
            Automatic Classroom Rush
          </Link>
          <span className={`badge ${online ? "online" : "offline"}`}>
            <span className="dot" /> {online ? "Online (sigma)" : "Offline (cooked)"}
          </span>
          <button className="btn ghost small" onClick={logout}>
            ออกจากระบบ
          </button>
        </div>
      </header>

      {err && <p className="error">{err}</p>}

      {!data ? (
        <p className="muted">{err ? "" : "กำลังโหลด... skibidi..."}</p>
      ) : !t ? (
        <section className="card">
          <p>ยังไม่มีข้อมูลจากอุปกรณ์ ตรวจสอบว่า ESP32 เชื่อม Wi-Fi และตั้งค่า API_BASE / DEVICE_TOKEN ถูกต้อง</p>
        </section>
      ) : (
        <>
          <section className="card hero" style={{ borderColor: level?.color }}>
            <div>
              <p className="muted">PM2.5</p>
              <p className={`big ${bad ? "shake" : ""}`}>
                {t.valid ? t.pm25 : "--"} <span className="unit">µg/m³</span>
              </p>
              <p className="level" style={{ color: level?.color }}>
                {t.valid ? level?.label : "เซนเซอร์อ่านค่าไม่ได้"}
              </p>
              {t.valid && <p className="meme">{caption}</p>}
            </div>
            <Sparkline points={history} />
          </section>

          <section className="grid">
            <Stat label="PM1.0" value={t.valid ? t.pm1 : null} />
            <Stat label="PM2.5" value={t.valid ? t.pm25 : null} />
            <Stat label="PM10" value={t.valid ? t.pm10 : null} />
          </section>

          <p className="muted small">
            อัปเดตล่าสุด {formatAgo(data.serverTime - t.timestamp)} ·{" "}
            {new Date(t.timestamp).toLocaleString("th-TH")}
            {typeof t.rssi === "number" && ` · Wi-Fi ${t.rssi} dBm`}
          </p>
        </>
      )}

      <section className="card">
        <div className="row">
          <h2>พัดลม 🌀</h2>
          <span className={`badge ${t?.fanSpeed ? "on" : "off"}`}>
            ความเร็วจากอุปกรณ์: {t ? (t.fanSpeed === 0 ? "ปิด" : `${t.fanSpeed}%`) : "-"}
          </span>
        </div>
        <div className="fan-control">
          <label className="fan-slider-label" htmlFor="fan-speed">
            ความเร็วพัดลม <strong>{fanSpeed}%</strong>
          </label>
          <input
            id="fan-speed"
            className="fan-slider"
            type="range"
            min="0"
            max="100"
            step="5"
            value={fanSpeed}
            onChange={(event) => setFanSpeed(Number(event.target.value))}
            disabled={sending || !online}
          />
          <div className="row">
            <span className="muted small">0% = ปิด · 100% = เร็วสุด (max aura)</span>
            <button
              className="btn primary"
              disabled={sending || !online}
              onClick={() => sendDeviceCommand(fanSpeed, t?.light ?? false)}
            >
              ตั้งค่าความเร็ว
            </button>
          </div>
        </div>
        <p className="muted small">
          {!online
            ? "อุปกรณ์ออฟไลน์ ส่งคำสั่งไม่ได้ (cooked)"
            : cmd
              ? `คำสั่งล่าสุด: พัดลม ${cmd.fanSpeed}% · ไฟ ${cmd.light ? "เปิด" : "ปิด"} · ${STATUS_TEXT[cmd.status]}`
              : STATUS_TEXT.none}
        </p>
      </section>

      <section className="card">
        <div className="row">
          <div>
            <h2>ไฟ 💡</h2>
            <p className="muted small">
              สถานะจากอุปกรณ์: {t ? (t.light ? "เปิด" : "ปิด") : "-"}
            </p>
          </div>
          <button
            className={`btn ${t?.light ? "primary" : ""}`}
            disabled={sending || !online}
            onClick={() => sendDeviceCommand(t?.fanSpeed ?? fanSpeed, !(t?.light ?? false))}
          >
            {t?.light ? "ปิดไฟ" : "เปิดไฟ"}
          </button>
        </div>
      </section>

      <footer className="legend">
        {AQI_LEVELS.map((l, i) => (
          <span key={l.label}>
            <i style={{ background: l.color }} />
            {l.label} ({i === 0 ? 0 : AQI_LEVELS[i - 1].max}
            {l.max === Infinity ? "+" : `–${l.max}`})
          </span>
        ))}
      </footer>
    </div>
  );
}

function Stat({ label, value }: { label: string; value: number | null }) {
  return (
    <div className="card stat">
      <p className="muted">{label}</p>
      <p className="mid">{value ?? "--"}</p>
      <p className="muted small">µg/m³</p>
    </div>
  );
}

function Sparkline({ points }: { points: { t: number; v: number }[] }) {
  if (points.length < 2) {
    return <div className="spark empty muted small">กราฟจะแสดงระหว่างเปิดหน้านี้</div>;
  }
  const w = 240;
  const h = 70;
  const max = Math.max(...points.map((p) => p.v), 10);
  const step = w / (points.length - 1);
  const d = points
    .map((p, i) => `${i === 0 ? "M" : "L"}${(i * step).toFixed(1)},${(h - (p.v / max) * (h - 4) - 2).toFixed(1)}`)
    .join(" ");
  return (
    <svg className="spark" viewBox={`0 0 ${w} ${h}`} preserveAspectRatio="none" aria-label="PM2.5 trend">
      <path d={d} fill="none" stroke="currentColor" strokeWidth="3" vectorEffect="non-scaling-stroke" />
    </svg>
  );
}