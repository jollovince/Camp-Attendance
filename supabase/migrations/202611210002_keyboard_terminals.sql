-- Keyboard terminals (2026-11-21): lets the owner present the website without hardware.
-- Only devices marked simulated can be driven this way; the real ESP32 terminal cannot.
-- Scans and enrollment steps go through the same ingest_device_event / device_enrollment
-- functions as real hardware, so every attendance rule still applies.
alter table public.devices add column simulated boolean not null default false;
update public.devices set simulated = true where id in ('terminal-1', 'terminal-2');

create function private.is_owner() returns boolean
language sql stable security definer set search_path = '' as $$
  select private.valid_firebase_identity() and exists (
    select 1 from public.user_profiles p
    where p.firebase_uid = auth.jwt()->>'sub' and p.is_active and p.role = 'owner');
$$;
revoke all on function private.is_owner() from public;
grant execute on function private.is_owner() to authenticated;

-- Scan one enrolled employee at a keyboard terminal, as if card + finger matched.
create function public.simulate_scan(p_device_id text, p_employee_id text) returns jsonb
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
    credential.rfid_uid, credential.fingerprint_template_id, extract(epoch from now())::bigint);
  return result || jsonb_build_object('employeeName', (select full_name from public.employees where id = p_employee_id));
end; $$;
revoke all on function public.simulate_scan(text, text) from public, anon;
grant execute on function public.simulate_scan(text, text) to authenticated;

-- Advance an enrollment job on a keyboard terminal by one hardware step.
create function public.simulate_enrollment_step(p_job_id uuid) returns jsonb
language plpgsql security definer set search_path = '' as $$
declare job public.enrollment_jobs; terminal public.devices; token text; next_step text;
        uid text; finger integer;
begin
  if not private.is_owner() then raise exception 'Only the owner can use keyboard terminals.' using errcode='42501'; end if;
  select * into job from public.enrollment_jobs where id = p_job_id;
  select * into terminal from public.devices where id = job.device_id;
  if job.id is null or not terminal.simulated then raise exception 'No keyboard enrollment found.' using errcode='22023'; end if;
  if job.status not in ('queued', 'running') or job.expires_at < now()
    then return jsonb_build_object('state', job.status, 'step', job.step); end if;
  next_step := case job.step
    when 'tap_card' then 'place_finger' when 'place_finger' then 'remove_finger'
    when 'remove_finger' then 'place_again' when 'place_again' then 'saving'
    when 'saving' then 'completed' else 'tap_card' end;
  select token_hash into token from private.device_credentials where device_id = job.device_id;
  if next_step = 'completed' then
    uid := regexp_replace(upper(substr(md5(random()::text || clock_timestamp()::text), 1, 8)), '(..)(..)(..)(..)', '\1 \2 \3 \4');
    select coalesce(max(fingerprint_template_id), 1) + 1 into finger from public.employee_credentials where device_id = job.device_id;
    return public.device_enrollment(job.device_id, token, job.id, 'completed', uid, finger) || jsonb_build_object('step', 'completed');
  end if;
  return public.device_enrollment(job.device_id, token, job.id, next_step) || jsonb_build_object('step', next_step);
end; $$;
revoke all on function public.simulate_enrollment_step(uuid) from public, anon;
grant execute on function public.simulate_enrollment_step(uuid) to authenticated;
