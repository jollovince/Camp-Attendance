-- Attendance rules agreed on 2026-11-21:
--  * Time in / time out: the first verified scan of a Manila calendar day is the time in;
--    the latest later scan that day is the time out (earlier "outs" stay as history).
--  * A scan within 5 minutes of the same employee's previous scan is not recorded.
--  * The terminal's capture time (RTC/NTP) is the scan time when plausible; otherwise
--    the server reception time is used. received_at is kept as the upload time.
--  * Employees may be enrolled at more than one terminal to work at other branches.
--    The scan is recorded under the terminal's branch; home_branch_id keeps their own.

-- 1. One card + fingerprint per employee per terminal --------------------------------
create table public.employee_credentials (
  employee_id text not null references public.employees(id) on delete cascade,
  device_id text not null references public.devices(id),
  rfid_uid text not null check (rfid_uid ~ '^([A-F0-9]{2} ){3}[A-F0-9]{2}(( [A-F0-9]{2}){3}|( [A-F0-9]{2}){6})?$'),
  fingerprint_template_id integer not null check (fingerprint_template_id between 1 and 65535),
  enrolled_at timestamptz not null default now(),
  primary key (employee_id, device_id),
  unique (device_id, rfid_uid),
  unique (device_id, fingerprint_template_id)
);
insert into public.employee_credentials(employee_id, device_id, rfid_uid, fingerprint_template_id)
  select id, assigned_device_id, rfid_uid, fingerprint_template_id from public.employees
  where rfid_uid is not null and fingerprint_template_id is not null;

-- Security-definer helper so employees <-> credentials policies do not recurse.
create function private.can_read_employee(target text) returns boolean
language sql stable security definer set search_path = '' as $$
  select exists (select 1 from public.employees e where e.id = target and private.can_read_branch(e.branch_id))
      or exists (select 1 from public.employee_credentials c join public.devices d on d.id = c.device_id
                 where c.employee_id = target and private.can_read_branch(d.branch_id));
$$;
revoke all on function private.can_read_employee(text) from public;
grant execute on function private.can_read_employee(text) to authenticated;

alter table public.employee_credentials enable row level security;
revoke all on public.employee_credentials from anon, authenticated;
grant select on public.employee_credentials to authenticated;
create policy credential_read on public.employee_credentials for select to authenticated
  using (private.can_read_employee(employee_id));
-- Branches that host a visiting employee can see who that employee is.
create policy employee_read_visiting on public.employees for select to authenticated
  using (private.can_read_employee(id));

-- 2. Scan time and home branch on each attendance event -----------------------------
alter table public.attendance_events
  add column scanned_at timestamptz,
  add column captured_at timestamptz,
  add column home_branch_id text references public.branches(id);
update public.attendance_events a set home_branch_id = e.branch_id from public.employees e where e.id = a.employee_id;
update public.attendance_events set scanned_at = received_at;
alter table public.attendance_events alter column scanned_at set not null, alter column scanned_at set default now();
create index attendance_employee_scanned on public.attendance_events(employee_id, scanned_at);
create index attendance_branch_scanned on public.attendance_events(branch_id, scanned_at desc);
-- The home branch can follow its employees' scans at other branches.
create policy event_read_home on public.attendance_events for select to authenticated
  using (private.can_read_branch(home_branch_id));

-- 3. Daily time in / time out ---------------------------------------------------------
create view public.daily_attendance with (security_invoker = true) as
select a.employee_id,
       (a.scanned_at at time zone 'Asia/Manila')::date as work_date,
       min(a.scanned_at) as time_in,
       case when count(*) > 1 then max(a.scanned_at) end as time_out,
       count(*)::int as scans,
       (array_agg(a.branch_id order by a.scanned_at))[1] as time_in_branch_id,
       case when count(*) > 1 then (array_agg(a.branch_id order by a.scanned_at desc))[1] end as time_out_branch_id
from public.attendance_events a
group by a.employee_id, (a.scanned_at at time zone 'Asia/Manila')::date;
revoke all on public.daily_attendance from anon, authenticated;
grant select on public.daily_attendance to authenticated;

-- 4. Device ingestion ------------------------------------------------------------------
drop function public.ingest_device_event(text, text, text, text, integer);
create function public.ingest_device_event(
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
      and (a.scanned_at at time zone 'Asia/Manila')::date = (scan_time at time zone 'Asia/Manila')::date);
  insert into public.attendance_events(id,event_id,device_id,employee_id,branch_id,rfid_uid,fingerprint_template_id,
                                       scanned_at,captured_at,home_branch_id)
    values(receipt,p_event_id,p_device_id,employee.id,terminal.branch_id,p_rfid_uid,p_fingerprint_id,
           scan_time,captured,employee.branch_id);
  update public.devices set last_seen_at = now() where id = p_device_id;
  return jsonb_build_object('status',201,'eventId',p_event_id,'receiptId',receipt,'duplicate',false,
    'entry', case when first_today then 'time_in' else 'time_out' end);
end;
$$;
revoke all on function public.ingest_device_event(text,text,text,text,integer,bigint) from public, anon, authenticated;
grant execute on function public.ingest_device_event(text,text,text,text,integer,bigint) to service_role;

-- 5. Enrollment at the home terminal or at another branch's terminal ------------------
drop function public.start_employee_enrollment(text);
create function public.start_employee_enrollment(p_employee_id text, p_device_id text default null)
returns public.enrollment_jobs language plpgsql security definer set search_path = '' as $$
declare employee public.employees; terminal public.devices; job public.enrollment_jobs;
begin
 select * into employee from public.employees where id = p_employee_id;
 if employee.id is null or not private.can_read_branch(employee.branch_id)
  then raise exception 'Employee access denied.' using errcode='42501'; end if;
 select * into terminal from public.devices where id = coalesce(p_device_id, employee.assigned_device_id) for update;
 if terminal.id is null or not private.can_read_branch(terminal.branch_id)
  then raise exception 'Terminal access denied.' using errcode='42501'; end if;
 -- Lock terminal before the employee, as the device completion endpoint does.
 select * into employee from public.employees where id = p_employee_id for update;
 if terminal.id = employee.assigned_device_id then
  if employee.status <> 'inactive' or exists (select 1 from public.employee_credentials c
     where c.employee_id = employee.id and c.device_id = terminal.id)
   then raise exception 'This employee already has hardware credentials.' using errcode='22023'; end if;
 else
  if employee.status <> 'active'
   then raise exception 'Enroll the employee at their home terminal first.' using errcode='22023'; end if;
  if exists (select 1 from public.employee_credentials c where c.employee_id = employee.id and c.device_id = terminal.id)
   then raise exception 'This employee is already enrolled at that terminal.' using errcode='22023'; end if;
 end if;
 if terminal.status <> 'active' or not exists (select 1 from public.branches where id = terminal.branch_id and is_active)
  then raise exception 'Terminal or branch is inactive.' using errcode='22023'; end if;
 update public.enrollment_jobs set status='expired',step='expired',error_code='TIMEOUT'
  where device_id=terminal.id and status in ('queued','running') and expires_at < now();
 select * into job from public.enrollment_jobs where device_id=terminal.id and status in ('queued','running');
 if found then
  if job.employee_id=p_employee_id then return job; end if;
  raise exception 'This terminal is enrolling another employee. Finish it or wait for its timeout.' using errcode='22023';
 end if;
 insert into public.enrollment_jobs(employee_id,device_id,branch_id,requested_by)
  values(employee.id,terminal.id,terminal.branch_id,auth.jwt()->>'sub') returning * into job;
 return job;
end; $$;
revoke all on function public.start_employee_enrollment(text,text) from public, anon;
grant execute on function public.start_employee_enrollment(text,text) to authenticated;

create or replace function public.device_enrollment(p_device_id text,p_token_hash text,p_job_id uuid default null,
 p_step text default null,p_uid text default null,p_finger integer default null,p_error text default null)
returns jsonb language plpgsql security definer set search_path = '' as $$
declare terminal public.devices; job public.enrollment_jobs; employee public.employees; home boolean;
begin
 select * into terminal from public.devices where id=p_device_id for update;
 if terminal.id is null or terminal.status<>'active' or not exists (
  select 1 from private.device_credentials where device_id=p_device_id and token_hash=p_token_hash
 ) then return jsonb_build_object('status',401,'error','Unauthorized device'); end if;
 if not exists(select 1 from public.branches where id=terminal.branch_id and is_active)
  then return jsonb_build_object('status',403,'error','Inactive branch'); end if;
 update public.enrollment_jobs set status='expired',step='expired',error_code='TIMEOUT'
  where device_id=p_device_id and status in ('queued','running') and expires_at < now();
 if p_job_id is null then
  select * into job from public.enrollment_jobs where device_id=p_device_id and status in ('queued','running');
  if not found then return jsonb_build_object('status',200,'job',null); end if;
  update public.enrollment_jobs set status='running' where id=job.id;
  return jsonb_build_object('status',200,'job',job.id);
 end if;
 select * into job from public.enrollment_jobs where id=p_job_id and device_id=p_device_id for update;
 if not found then return jsonb_build_object('status',404,'error','Unknown job'); end if;
 if job.status in ('completed','failed','expired') then
  if job.status='completed' and p_step='completed' and (p_uid is distinct from job.rfid_uid or p_finger is distinct from job.fingerprint_template_id)
   then return jsonb_build_object('status',409,'error','Result conflict'); end if;
  return jsonb_build_object('status',200,'jobId',job.id,'state',job.status,'ack',true);
 end if;
 if p_step='failed' then
  update public.enrollment_jobs set status='failed',step='failed',error_code=left(coalesce(p_error,'HARDWARE_ERROR'),64) where id=job.id;
 elsif p_step='completed' then
  if p_uid is null or p_uid !~ '^([A-F0-9]{2} ){3}[A-F0-9]{2}(( [A-F0-9]{2}){3}|( [A-F0-9]{2}){6})?$' or p_finger is null or p_finger not between 2 and 65535
   then return jsonb_build_object('status',400,'error','Invalid hardware result'); end if;
  select * into employee from public.employees where id=job.employee_id for update;
  home := employee.assigned_device_id = p_device_id;
  if (home and employee.status <> 'inactive') or (not home and employee.status <> 'active')
    or exists(select 1 from public.employee_credentials where employee_id=employee.id and device_id=p_device_id)
    or exists(select 1 from public.employee_credentials where device_id=p_device_id and (rfid_uid=p_uid or fingerprint_template_id=p_finger)) then
   update public.enrollment_jobs set status='failed',step='failed',error_code='MAPPING_CONFLICT' where id=job.id;
   return jsonb_build_object('status',200,'jobId',job.id,'state','failed','ack',true);
  end if;
  insert into public.employee_credentials(employee_id,device_id,rfid_uid,fingerprint_template_id)
   values(employee.id,p_device_id,p_uid,p_finger);
  if home then
   update public.employees set rfid_uid=p_uid,fingerprint_template_id=p_finger,status='active' where id=employee.id;
  end if;
  update public.enrollment_jobs set status='completed',step='completed',rfid_uid=p_uid,fingerprint_template_id=p_finger,completed_at=now() where id=job.id;
 elsif p_step in ('waiting_for_mega','tap_card','place_finger','remove_finger','place_again','saving') then
  update public.enrollment_jobs set step=p_step,status='running' where id=job.id;
  return jsonb_build_object('status',200,'jobId',job.id,'ack',false);
 else return jsonb_build_object('status',400,'error','Invalid step'); end if;
 select * into job from public.enrollment_jobs where id=p_job_id;
 return jsonb_build_object('status',200,'jobId',job.id,'state',job.status,'ack',true);
end; $$;
revoke all on function public.device_enrollment(text,text,uuid,text,text,integer,text) from public,anon,authenticated;
grant execute on function public.device_enrollment(text,text,uuid,text,text,integer,text) to service_role;

alter publication supabase_realtime add table public.employee_credentials;
