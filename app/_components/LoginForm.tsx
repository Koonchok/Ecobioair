"use client";

import { useState } from "react";

export default function LoginForm() {
  const [pin, setPin] = useState("");
  const [err, setErr] = useState("");
  const [busy, setBusy] = useState(false);

  async function submit(e: React.FormEvent) {
    e.preventDefault();
    setBusy(true);
    setErr("");
    try {
      const res = await fetch("/api/auth/login", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ pin }),
      });
      if (res.ok) {
        window.location.reload();
        return;
      }
      const data = await res.json().catch(() => ({}));
      setErr(data.error ?? `เข้าสู่ระบบไม่สำเร็จ (${res.status})`);
    } catch {
      setErr("เชื่อมต่อ Server ไม่ได้");
    } finally {
      setBusy(false);
    }
  }

  return (
    <form className="card login" onSubmit={submit}>
      <h1>AirSense</h1>
      <p className="muted">ใส่ PIN เพื่อเข้า Dashboard</p>
      <input
        type="password"
        inputMode="numeric"
        autoComplete="current-password"
        placeholder="PIN"
        value={pin}
        onChange={(e) => setPin(e.target.value)}
        maxLength={64}
        autoFocus
      />
      <button className="btn primary" disabled={busy || !pin}>
        {busy ? "กำลังตรวจสอบ..." : "เข้าสู่ระบบ"}
      </button>
      {err && <p className="error">{err}</p>}
    </form>
  );
}
