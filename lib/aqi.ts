// ระดับคุณภาพอากาศจาก PM2.5 (µg/m³, ค่าเฉลี่ย 24 ชม.)
// อ้างอิงช่วงค่าตามเกณฑ์ AQI ของกรมควบคุมมลพิษ (ฉบับปรับปรุงปี 2566)
// หมายเหตุ: Dashboard ใช้ค่าขณะนั้น ไม่ใช่ค่าเฉลี่ย 24 ชม. จึงเป็นค่าโดยประมาณ

export type AqiLevel = {
  label: string;
  color: string;
  max: number;
};

export const AQI_LEVELS: AqiLevel[] = [
  { label: "ดีมาก", color: "#3b82f6", max: 15 },
  { label: "ดี", color: "#22c55e", max: 25 },
  { label: "ปานกลาง", color: "#eab308", max: 37.5 },
  { label: "เริ่มมีผลต่อสุขภาพ", color: "#f97316", max: 75 },
  { label: "มีผลต่อสุขภาพ", color: "#ef4444", max: Infinity },
];

export function aqiFromPm25(pm25: number): AqiLevel {
  return AQI_LEVELS.find((l) => pm25 <= l.max) ?? AQI_LEVELS[AQI_LEVELS.length - 1];
}
