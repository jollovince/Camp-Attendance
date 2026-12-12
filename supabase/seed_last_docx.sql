-- Staff list from Last.docx (Camp 1-4), with a default weekly schedule and the sample leave.
-- Safe to run twice: employees are matched by full name.
begin;
with src(full_name,position,employment_type,branch_id,device_id) as (values
  ('Harold Steven Jara','Team Leader','full_time','branch-1','device-1'),
  ('Justin Kidd','Barista','full_time','branch-1','device-1'),
  ('Nixon Nepomuceno','Barista','full_time','branch-1','device-1'),
  ('Jonathan Quintin','Barista','full_time','branch-1','device-1'),
  ('Micaella Gaupo','Cashier / Barista','part_time','branch-1','device-1'),
  ('Dale Robertson','Barista','full_time','branch-2','device-2'),
  ('Rouel Mejia','Barista','full_time','branch-2','device-2'),
  ('Tanaka Eduard','Barista','full_time','branch-2','device-2'),
  ('Bernadeth Biason','Cashier / Barista','full_time','branch-2','device-2'),
  ('Imee Avanceña Alejo','Cashier / Barista','part_time','branch-2','device-2'),
  ('Jason Guevarra','Team Leader','full_time','branch-3','device-3'),
  ('Hirokie Vicuña','Barista','full_time','branch-3','device-3'),
  ('Jim Maligaya','Barista','full_time','branch-3','device-3'),
  ('Ashley Lazarte','Cashier / Barista','part_time','branch-3','device-3'),
  ('Christian Alinsod','Barista','full_time','branch-3','device-3'),
  ('Zedrick Vicente','Barista','full_time','branch-3','device-3'),
  ('Gieron Pagarigan','Management Trainee','full_time','branch-4','device-4'),
  ('Dominic Jara','Barista','part_time','branch-4','device-4'),
  ('Drei Samaniego','Barista','full_time','branch-4','device-4'),
  ('Richardson Ortega','Barista','full_time','branch-4','device-4'),
  ('Stephen Tividad','Barista','full_time','branch-4','device-4'),
  ('Clyde Timothy','Barista','full_time','branch-4','device-4')
), ins as (
  select gen_random_uuid()::text id, s.* from src s
  where not exists (select 1 from public.employees e where e.full_name = s.full_name)
)
insert into public.employees(id,employee_code,full_name,position,branch_id,assigned_device_id,status,employment_type)
select id,'EMP-'||upper(replace(id,'-','')),full_name,position,branch_id,device_id,'inactive',employment_type from ins;

-- Default schedule: on duty Monday to Saturday, rest on Sunday.
-- Camp 1 shift 5:00 PM - 3:30 AM; Camps 2-4 shift 4:00 PM - 3:00 AM.
insert into public.employee_schedules(employee_id,weekday,status,shift_start,shift_end,updated_by)
select e.id, d.wd,
       case when d.wd = 0 then 'rest' else 'on_duty' end,
       case when d.wd = 0 then null when e.branch_id = 'branch-1' then time '17:00' else time '16:00' end,
       case when d.wd = 0 then null when e.branch_id = 'branch-1' then time '03:30' else time '03:00' end,
       'Admin'
from public.employees e cross join generate_series(0,6) d(wd)
where e.full_name in (select full_name from (values ('Harold Steven Jara'),('Justin Kidd'),('Nixon Nepomuceno'),('Jonathan Quintin'),('Micaella Gaupo'),('Dale Robertson'),('Rouel Mejia'),('Tanaka Eduard'),('Bernadeth Biason'),('Imee Avanceña Alejo'),('Jason Guevarra'),('Hirokie Vicuña'),('Jim Maligaya'),('Ashley Lazarte'),('Christian Alinsod'),('Zedrick Vicente'),('Gieron Pagarigan'),('Dominic Jara'),('Drei Samaniego'),('Richardson Ortega'),('Stephen Tividad'),('Clyde Timothy')) v(full_name))
on conflict (employee_id,weekday) do nothing;

insert into public.employee_leaves(employee_id,branch_id,leave_type,start_date,end_date,reason,status,recorded_by)
select e.id,e.branch_id,'Emergency Leave','2026-12-08','2026-12-09','Personal Emergency','approved','Admin'
from public.employees e where e.full_name = 'Justin Kidd'
  and not exists (select 1 from public.employee_leaves l where l.employee_id = e.id and l.start_date = '2026-12-08');
commit;
select b.name, count(*) from public.employees e join public.branches b on b.id=e.branch_id group by b.name order by b.name;
