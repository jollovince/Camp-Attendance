-- Keyboard terminals record every key press (2026-11-21): the 5-minute duplicate limit applies
-- only to real terminals, so a presenter can show time in, then time out, right away.
-- Real hardware (devices.simulated = false) is unchanged.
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
  if found and not terminal.simulated then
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

-- Keyboard scans use the server's exact time (sub-second), so two quick key presses are
-- still ordered as time in, then time out.
create or replace function public.simulate_scan(p_device_id text, p_employee_id text) returns jsonb
language plpgsql security definer set search_path = '' as $$
declare terminal public.devices; credential public.employee_credentials; token text; result jsonb;
begin
  if not private.is_owner() then raise exception 'Only the owner can use keyboard terminals.' using errcode='42501'; end if;
  select * into terminal from public.devices where id = p_device_id;
  if terminal.id is null or not terminal.simulated or terminal.status <> 'active'
    then raise exception 'Choose an active keyboard terminal.' using errcode='22023'; end if;
  select * into credential from public.employee_credentials where device_id = p_device_id and employee_id = p_employee_id;
  if not found then raise exception 'This employee is not enrolled at that terminal.' using errcode='22023'; end if;
  select token_hash into token from private.device_credentials where device_id = p_device_id;
  result := public.ingest_device_event(p_device_id, token, replace(gen_random_uuid()::text, '-', ''),
    credential.rfid_uid, credential.fingerprint_template_id, null);
  return result || jsonb_build_object('employeeName', (select full_name from public.employees where id = p_employee_id));
end; $$;
