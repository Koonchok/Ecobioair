-- AirSense: วางทั้งไฟล์นี้ใน Supabase > SQL Editor > New query แล้วกด Run
-- รันซ้ำได้ ไม่ทำให้ข้อมูลเสีย

-- 1) สถานะล่าสุดของอุปกรณ์ (1 แถวต่อ 1 อุปกรณ์) ------------------------------
create table if not exists public.device_state (
  device_id       text primary key,

  -- ค่าล่าสุดที่ ESP32 ส่งมา
  pm1             integer,
  pm25            integer,
  pm10            integer,
  fan             boolean not null default false, -- legacy
  fan_speed       integer not null default 0,
  light           boolean not null default false,
  valid           boolean not null default false,
  ack_command_id  text not null default '',
  rssi            integer,
  uptime_s        integer,
  last_seen_at    timestamptz,          -- เวลาที่ Server ได้รับ telemetry ล่าสุด

  -- คำสั่งล่าสุดจาก Dashboard
  command_id         text,
  command_fan        boolean, -- legacy
  command_fan_speed  integer,
  command_light      boolean,
  command_created_at timestamptz,

  -- มีคนเปิด Dashboard อยู่ถึงเวลานี้ (ใช้ปรับความถี่การส่งของ ESP32)
  viewer_until    timestamptz,

  -- สถานะเซนเซอร์และแอร์จากบอร์ดห้องเรียน
  classroom_temp_in          real,
  classroom_ldr_left          integer,
  classroom_pir_detected      boolean,
  classroom_sensor_error      boolean,
  classroom_ac_is_on          boolean,
  classroom_system_off        boolean,
  classroom_emergency_mode    boolean,
  classroom_ir_mode           integer,
  classroom_seen_at           timestamptz,
  classroom_ack_command_id    text not null default '',

  -- คำสั่งล่าสุดจากหน้า Classroom
  classroom_command_id                    text,
  classroom_command_system_off            boolean,
  classroom_command_emergency_mode        boolean,
  classroom_command_apply_target          boolean,
  classroom_command_target_ac_temp        integer,
  classroom_command_ir_mode               integer,
  classroom_command_light_left            boolean not null default false,
  classroom_command_light_right           boolean not null default false,
  classroom_command_apply_lights          boolean not null default false,
  classroom_command_created_at            timestamptz
);

alter table public.device_state
  add column if not exists fan_speed integer not null default 0,
  add column if not exists light boolean not null default false,
  add column if not exists command_fan_speed integer,
  add column if not exists command_light boolean,
  add column if not exists classroom_temp_in real,
  add column if not exists classroom_ldr_left integer,
  add column if not exists classroom_pir_detected boolean,
  add column if not exists classroom_sensor_error boolean,
  add column if not exists classroom_ac_is_on boolean,
  add column if not exists classroom_system_off boolean,
  add column if not exists classroom_emergency_mode boolean,
  add column if not exists classroom_ir_mode integer,
  add column if not exists classroom_seen_at timestamptz,
  add column if not exists classroom_ack_command_id text not null default '',
  add column if not exists classroom_command_id text,
  add column if not exists classroom_command_system_off boolean,
  add column if not exists classroom_command_emergency_mode boolean,
  add column if not exists classroom_command_apply_target boolean,
  add column if not exists classroom_command_target_ac_temp integer,
  add column if not exists classroom_command_ir_mode integer,
  add column if not exists classroom_command_light_left boolean not null default false,
  add column if not exists classroom_command_light_right boolean not null default false,
  add column if not exists classroom_command_apply_lights boolean not null default false,
  add column if not exists classroom_command_created_at timestamptz;

insert into public.device_state (device_id)
values ('airsense-001')
on conflict (device_id) do nothing;

-- 2) นับจำนวนครั้งที่ใส่ PIN ผิด (rate limit) -----------------------------------
create table if not exists public.login_attempts (
  ip            text primary key,
  fails         integer not null default 0,
  last_fail_at  timestamptz not null default now()
);

-- เพิ่มตัวนับแบบ atomic; ถ้าครั้งล่าสุดเก่ากว่า window ให้เริ่มนับใหม่
create or replace function public.register_login_failure(p_ip text, p_window_seconds integer)
returns integer
language sql
as $$
  insert into public.login_attempts as la (ip, fails, last_fail_at)
  values (p_ip, 1, now())
  on conflict (ip) do update
    set fails = case
                  when la.last_fail_at < now() - make_interval(secs => p_window_seconds) then 1
                  else la.fails + 1
                end,
        last_fail_at = now()
  returning fails;
$$;

-- 3) ความปลอดภัย -----------------------------------------------------------------
-- เปิด RLS โดยไม่สร้าง policy = anon/public key อ่านเขียนตารางเหล่านี้ไม่ได้เลย
-- มีแค่ Server (Next.js) ที่ใช้ secret / service_role key เท่านั้นที่เข้าถึงได้
alter table public.device_state   enable row level security;
alter table public.login_attempts enable row level security;

-- โปรเจกต์ Supabase รุ่นใหม่ไม่ให้สิทธิ์ตารางกับ service_role อัตโนมัติ ต้อง GRANT เอง
-- (ให้เฉพาะที่โค้ดใช้จริง)
revoke all on table public.device_state   from anon, authenticated;
revoke all on table public.login_attempts from anon, authenticated;
grant usage on schema public to service_role;
grant select, update                 on table public.device_state   to service_role;
grant select, insert, update, delete on table public.login_attempts to service_role;

revoke execute on function public.register_login_failure(text, integer) from public, anon, authenticated;
grant  execute on function public.register_login_failure(text, integer) to service_role;
