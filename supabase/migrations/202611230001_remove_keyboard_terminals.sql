-- Removes the keyboard terminals used to record the website without hardware (user request,
-- 2026-11-23). Every terminal applies the 5-minute duplicate limit again. Migrations
-- 202611210002 and 202611210003 stay in history; this one undoes them.
drop function if exists public.simulate_scan(text, text);
drop function if exists public.simulate_enrollment_step(uuid);
drop function if exists private.is_owner();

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

delete from public.attendance_events where device_id in ('terminal-1', 'terminal-2');
delete from public.enrollment_jobs where device_id in ('terminal-1', 'terminal-2');
delete from public.employee_credentials where device_id in ('terminal-1', 'terminal-2');
delete from private.device_credentials where device_id in ('terminal-1', 'terminal-2');
delete from public.devices where id in ('terminal-1', 'terminal-2')
  and not exists (select 1 from public.employees e where e.assigned_device_id = public.devices.id);
delete from public.branches b where b.id = 'branch-2'
  and not exists (select 1 from public.devices d where d.branch_id = b.id)
  and not exists (select 1 from public.employees e where e.branch_id = b.id)
  and not exists (select 1 from public.attendance_events a where a.branch_id = b.id or a.home_branch_id = b.id)
  and not exists (select 1 from public.enrollment_jobs j where j.branch_id = b.id);
alter table public.devices drop column simulated;
