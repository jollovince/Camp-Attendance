-- Schedules, leaves, branch assignments and attendance approval (Last.docx, 2026-12-08).
-- 1. Camp 4 and one terminal record per branch (terminals 2-4 have no device credential yet,
--    so they cannot upload until an ESP32 is provisioned for them).
-- 2. Work day for night shifts: a scan before 06:00 Manila time belongs to the previous day,
--    so a 5:00 PM - 3:30 AM shift stays on one record.
-- 3. Weekly schedule per employee: on_duty (with shift times), rest, on_leave, unscheduled.
-- 4. Leave records entered by the administrator.
-- 5. Temporary branch assignments (lend an employee to another branch for a date range).
-- 6. Attendance approval per employee and work day: approved, pending, rejected.

insert into public.branches(id,name,is_active) values ('branch-4','Camp 4',true)
  on conflict (id) do nothing;
insert into public.devices(id,name,branch_id,status) values
  ('device-2','Terminal 2','branch-2','active'),
  ('device-3','Terminal 3','branch-3','active'),
  ('device-4','Terminal 4','branch-4','active')
  on conflict (id) do nothing;

-- 2. Work day ---------------------------------------------------------------------------
create or replace function private.work_date(ts timestamptz) returns date
language sql immutable set search_path = '' as $$
  select ((ts at time zone 'Asia/Manila') - interval '6 hours')::date;
$$;
grant execute on function private.work_date(timestamptz) to authenticated, service_role;

create or replace view public.daily_attendance with (security_invoker = true) as
select a.employee_id,
       private.work_date(a.scanned_at) as work_date,
       min(a.scanned_at) as time_in,
       case when count(*) > 1 then max(a.scanned_at) end as time_out,
       count(*)::int as scans,
       (array_agg(a.branch_id order by a.scanned_at))[1] as time_in_branch_id,
       case when count(*) > 1 then (array_agg(a.branch_id order by a.scanned_at desc))[1] end as time_out_branch_id
from public.attendance_events a
group by a.employee_id, private.work_date(a.scanned_at);
revoke all on public.daily_attendance from anon, authenticated;
grant select on public.daily_attendance to authenticated;

create or replace function public.ingest_device_event(
  p_device_id text, p_token_hash text, p_event_id text, p_rfid_uid text, p_fingerprint_id integer,
  p_captured_at bigint default null
) returns jsonb language plpgsql security definer set search_path = '' as $$
declare
  terminal public.devices; credential public.employee_credentials; employee public.employees;
  previous public.attendance_events; recent public.attendance_events;
  receipt text := p_device_id || ':' || p_event_id;
  captured timestamptz; scan_time timestamptz; first_today boolean;
begin
  if p_device_id is null or p_device_id !~ '^[A-Za-z0-9_-]{1,80}$'
    or p_event_id is null or p_event_id !~ '^[A-Za-z0-9_-]{1,80}$'
    or p_fingerprint_id is null or p_fingerprint_id not between 1 and 65535
    or p_rfid_uid is null or p_rfid_uid !~ '^([A-F0-9]{2} ){3}[A-F0-9]{2}(( [A-F0-9]{2}){3}|( [A-F0-9]{2}){6})?$'
    then return jsonb_build_object('status',400,'error','Invalid payload'); end if;
  -- A device lock serializes concurrent retries before the unique event insert.
  select * into terminal from public.devices where id = p_device_id for update;
  if not found or terminal.status <> 'active' or not exists (
    select 1 from private.device_credentials c where c.device_id = p_device_id and c.token_hash = p_token_hash
  ) then return jsonb_build_object('status',401,'error','Unauthorized device'); end if;
  if not exists (select 1 from public.branches b where b.id = terminal.branch_id and b.is_active)
    then return jsonb_build_object('status',403,'error','Inactive branch'); end if;
  select * into previous from public.attendance_events where device_id = p_device_id and event_id = p_event_id;
  if found then
    if previous.rfid_uid <> p_rfid_uid or previous.fingerprint_template_id <> p_fingerprint_id
      then return jsonb_build_object('status',409,'error','Event ID already used'); end if;
    return jsonb_build_object('status',200,'eventId',p_event_id,'receiptId',receipt,'duplicate',true);
  end if;
  select * into credential from public.employee_credentials c where c.device_id = p_device_id and c.rfid_uid = p_rfid_uid;
  if not found or credential.fingerprint_template_id <> p_fingerprint_id
    then return jsonb_build_object('status',403,'error','Employee mapping rejected'); end if;
  -- Lock the employee: concurrent scans at two terminals are checked one at a time.
  select * into employee from public.employees where id = credential.employee_id for update;
  if employee.status <> 'active' then return jsonb_build_object('status',403,'error','Employee mapping rejected'); end if;

  if p_captured_at is not null
     and p_captured_at between extract(epoch from now() - interval '30 days')::bigint
                           and extract(epoch from now() + interval '5 minutes')::bigint
    then captured := to_timestamp(p_captured_at); end if;
  scan_time := coalesce(captured, now());

  select * into recent from public.attendance_events a
    where a.employee_id = employee.id
      and a.scanned_at > scan_time - interval '5 minutes' and a.scanned_at < scan_time + interval '5 minutes'
    order by a.scanned_at desc limit 1;
  if found then
    -- Accepted as delivered, but not recorded: the device may drop it from its queue.
    return jsonb_build_object('status',200,'eventId',p_event_id,'receiptId',receipt,'duplicate',false,
      'ignored','recent_scan','previousScanAt',recent.scanned_at);
  end if;

  first_today := not exists (select 1 from public.attendance_events a
    where a.employee_id = employee.id and a.scanned_at < scan_time
      and private.work_date(a.scanned_at) = private.work_date(scan_time));
  insert into public.attendance_events(id,event_id,device_id,employee_id,branch_id,rfid_uid,fingerprint_template_id,
                                       scanned_at,captured_at,home_branch_id)
    values(receipt,p_event_id,p_device_id,employee.id,terminal.branch_id,p_rfid_uid,p_fingerprint_id,
           scan_time,captured,employee.branch_id);
  update public.devices set last_seen_at = now() where id = p_device_id;
  return jsonb_build_object('status',201,'eventId',p_event_id,'receiptId',receipt,'duplicate',false,
    'entry', case when first_today then 'time_in' else 'time_out' end);
end;
$$;

-- Shared check: active administrator who can see this employee.
create or replace function private.can_manage_employee(target text) returns boolean
language sql stable security definer set search_path = '' as $$
  select private.can_read_employee(target);
$$;
revoke all on function private.can_manage_employee(text) from public;
grant execute on function private.can_manage_employee(text) to authenticated;

create or replace function private.actor() returns text
language sql stable set search_path = '' as $$
  select coalesce(auth.jwt()->>'email', auth.jwt()->>'sub', 'admin');
$$;
grant execute on function private.actor() to authenticated;

-- 3. Weekly schedule --------------------------------------------------------------------
create table if not exists public.employee_schedules (
  employee_id text not null references public.employees(id) on delete cascade,
  weekday smallint not null check (weekday between 0 and 6),   -- 0 = Sunday
  status text not null check (status in ('on_duty','rest','on_leave','unscheduled')),
  shift_start time, shift_end time,
  updated_at timestamptz not null default now(),
  updated_by text not null default private.actor(),
  primary key (employee_id, weekday),
  check (status <> 'on_duty' or (shift_start is not null and shift_end is not null))
);

-- 4. Leave ------------------------------------------------------------------------------
create table if not exists public.employee_leaves (
  id uuid primary key default gen_random_uuid(),
  employee_id text not null references public.employees(id) on delete cascade,
  branch_id text not null references public.branches(id),
  leave_type text not null check (length(btrim(leave_type)) between 1 and 60),
  start_date date not null, end_date date not null,
  days integer generated always as (end_date - start_date + 1) stored,
  reason text not null default '' check (length(reason) <= 300),
  status text not null default 'pending' check (status in ('pending','approved','rejected')),
  recorded_by text not null default private.actor(),
  created_at timestamptz not null default now(),
  check (end_date >= start_date and end_date - start_date < 366)
);

-- 5. Temporary branch assignment --------------------------------------------------------
create table if not exists public.branch_assignments (
  id uuid primary key default gen_random_uuid(),
  employee_id text not null references public.employees(id) on delete cascade,
  branch_id text not null references public.branches(id),
  start_date date not null, end_date date not null,
  reason text not null default '' check (length(reason) <= 300),
  created_by text not null default private.actor(),
  created_at timestamptz not null default now(),
  check (end_date >= start_date and end_date - start_date < 366)
);

-- 6. Attendance approval ----------------------------------------------------------------
create table if not exists public.attendance_reviews (
  employee_id text not null references public.employees(id) on delete cascade,
  work_date date not null,
  status text not null check (status in ('approved','pending','rejected')),
  reviewed_by text not null default private.actor(),
  reviewed_at timestamptz not null default now(),
  primary key (employee_id, work_date)
);

-- Access: administrators read and change records of employees they can see.
alter table public.employee_schedules enable row level security;
alter table public.employee_leaves enable row level security;
alter table public.branch_assignments enable row level security;
alter table public.attendance_reviews enable row level security;
grant select, insert, update, delete on public.employee_schedules, public.employee_leaves,
  public.branch_assignments, public.attendance_reviews to authenticated;
create policy schedule_all on public.employee_schedules for all to authenticated
  using (private.can_manage_employee(employee_id)) with check (private.can_manage_employee(employee_id));
create policy leave_all on public.employee_leaves for all to authenticated
  using (private.can_manage_employee(employee_id)) with check (private.can_manage_employee(employee_id));
create policy assignment_read on public.branch_assignments for select to authenticated
  using (private.can_manage_employee(employee_id) or private.can_read_branch(branch_id));
create policy assignment_write on public.branch_assignments for all to authenticated
  using (private.can_manage_employee(employee_id))
  with check (private.can_manage_employee(employee_id) and private.can_read_branch(branch_id));
create policy review_all on public.attendance_reviews for all to authenticated
  using (private.can_manage_employee(employee_id)) with check (private.can_manage_employee(employee_id));
-- An employee lent to a branch is visible to that branch's administrators.
create policy employee_read_assigned on public.employees for select to authenticated
  using (exists (select 1 from public.branch_assignments b where b.employee_id = employees.id
                 and private.can_read_branch(b.branch_id)));
