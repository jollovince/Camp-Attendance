-- Sample attendance from Last (1).docx (Dec 8, 9, 11 and 12, 2026) plus one branch assignment.
-- Safe to run again: earlier sample rows (event_id starting with 'docx-') are replaced.

delete from public.attendance_events where event_id like 'docx-%';

with scans(name, device, at) as (values
  -- CAMP 1 · Dec 8 · 5:00 PM – 3:30 AM
  ('Harold Steven Jara', 'device-1', '2026-12-08 16:58+08'),
  ('Harold Steven Jara', 'device-1', '2026-12-09 01:00+08'),
  ('Nixon Nepomuceno',   'device-1', '2026-12-08 17:00+08'),
  ('Nixon Nepomuceno',   'device-1', '2026-12-09 04:00+08'),
  -- Borrowed from Camp 3 for Dec 8 (see branch assignment below)
  ('Christian Alinsod',  'device-1', '2026-12-08 17:00+08'),
  ('Christian Alinsod',  'device-1', '2026-12-09 03:30+08'),
  -- CAMP 2 · Dec 9 · 4:00 PM – 3:00 AM
  ('Dale Robertson',     'device-2', '2026-12-09 16:00+08'),
  ('Dale Robertson',     'device-2', '2026-12-10 03:00+08'),
  ('Rouel Mejia',        'device-2', '2026-12-09 16:00+08'),
  ('Rouel Mejia',        'device-2', '2026-12-10 04:00+08'),
  ('Tanaka Eduard',      'device-2', '2026-12-09 16:10+08'),
  -- CAMP 3 · Dec 11 · 4:00 PM – 3:00 AM
  ('Jason Guevarra',     'device-3', '2026-12-11 16:00+08'),
  ('Jason Guevarra',     'device-3', '2026-12-12 03:00+08'),
  ('Hirokie Vicuña',     'device-3', '2026-12-11 16:00+08'),
  ('Hirokie Vicuña',     'device-3', '2026-12-12 02:00+08'),
  ('Jim Maligaya',       'device-3', '2026-12-11 16:00+08'),
  ('Jim Maligaya',       'device-3', '2026-12-12 04:00+08'),
  -- CAMP 4 · Dec 12 · 4:00 PM – 3:00 AM (Stephen Tividad: no scan → Absent)
  ('Gieron Pagarigan',   'device-4', '2026-12-12 16:00+08'),
  ('Gieron Pagarigan',   'device-4', '2026-12-13 03:00+08'),
  ('Dominic Jara',       'device-4', '2026-12-12 16:00+08'),
  ('Dominic Jara',       'device-4', '2026-12-13 02:00+08'),
  ('Drei Samaniego',     'device-4', '2026-12-12 16:00+08'),
  ('Drei Samaniego',     'device-4', '2026-12-13 04:00+08'),
  ('Richardson Ortega',  'device-4', '2026-12-12 16:05+08'),
  ('Richardson Ortega',  'device-4', '2026-12-13 03:00+08'),
  ('Clyde Timothy',      'device-4', '2026-12-12 16:00+08'),
  ('Clyde Timothy',      'device-4', '2026-12-13 03:00+08')
)
insert into public.attendance_events
  (id, event_id, device_id, employee_id, branch_id, home_branch_id, rfid_uid, fingerprint_template_id,
   received_at, result, verification_method, scanned_at, captured_at)
select s.device || ':' || ev.event_id, ev.event_id, s.device, e.id, d.branch_id, e.branch_id,
       coalesce(e.rfid_uid, 'SAMPLE'), coalesce(e.fingerprint_template_id, 0),
       s.at::timestamptz, 'verified', 'rfid_and_fingerprint', s.at::timestamptz, s.at::timestamptz
from scans s
join public.employees e on e.full_name = s.name
join public.devices d on d.id = s.device
cross join lateral (select 'docx-' || md5(s.name || s.at) as event_id) ev;

-- Attendance status set by the administrator (Last (1).docx). The document lists "Late" as a
-- status for two people; Late is a classification here, so those days are Approved.
insert into public.attendance_reviews (employee_id, work_date, status, reviewed_by)
select e.id, r.day::date, r.status, 'Admin'
from (values
  ('Harold Steven Jara', '2026-12-08', 'approved'),
  ('Nixon Nepomuceno',   '2026-12-08', 'approved'),
  ('Christian Alinsod',  '2026-12-08', 'approved'),
  ('Dale Robertson',     '2026-12-09', 'approved'),
  ('Rouel Mejia',        '2026-12-09', 'rejected'),
  ('Tanaka Eduard',      '2026-12-09', 'pending'),
  ('Jason Guevarra',     '2026-12-11', 'approved'),
  ('Hirokie Vicuña',     '2026-12-11', 'approved'),
  ('Jim Maligaya',       '2026-12-11', 'absent'),
  ('Gieron Pagarigan',   '2026-12-12', 'approved'),
  ('Dominic Jara',       '2026-12-12', 'pending'),
  ('Drei Samaniego',     '2026-12-12', 'approved'),
  ('Richardson Ortega',  '2026-12-12', 'approved'),
  ('Clyde Timothy',      '2026-12-12', 'approved')
) r(name, day, status)
join public.employees e on e.full_name = r.name
on conflict (employee_id, work_date) do update set status = excluded.status, reviewed_by = excluded.reviewed_by, reviewed_at = now();

-- Justin Kidd: "Pending / Leave" in the document.
update public.employee_leaves set status = 'pending'
where employee_id = (select id from public.employees where full_name = 'Justin Kidd');

-- Branch assignment: Camp 1 lacks staff on Dec 8, so Christian Alinsod (Camp 3) is lent to Camp 1.
delete from public.branch_assignments
where employee_id = (select id from public.employees where full_name = 'Christian Alinsod') and start_date = '2026-12-08';
insert into public.branch_assignments (employee_id, branch_id, start_date, end_date, reason, created_by)
select id, 'branch-1', '2026-12-08', '2026-12-08', 'Camp 1 lacks staff', 'Admin'
from public.employees where full_name = 'Christian Alinsod';

-- Ages (estimated, young staff 19–28) for employees without one.
update public.employees e set age = a.age
from (values
  ('Ashley Lazarte', 20), ('Bernadeth Biason', 22), ('Christian Alinsod', 21), ('Clyde Timothy', 19),
  ('Dale Robertson', 23), ('Dominic Jara', 20), ('Drei Samaniego', 22), ('Gieron Pagarigan', 24),
  ('Harold Steven Jara', 27), ('Hirokie Vicuña', 21), ('Imee Avanceña Alejo', 23), ('Jason Guevarra', 26),
  ('Jim Maligaya', 22), ('Jonathan Quintin', 20), ('Justin Kidd', 21), ('Micaella Gaupo', 19),
  ('Nixon Nepomuceno', 24), ('Richardson Ortega', 25), ('Rouel Mejia', 23), ('Stephen Tividad', 20),
  ('Tanaka Eduard', 22), ('Zedrick Vicente', 19)
) a(name, age)
where e.full_name = a.name and e.age is null;
