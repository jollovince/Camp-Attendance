-- Last (1).docx: the administrator can mark a scanned day Absent, and branch places follow the document.

alter table public.attendance_reviews drop constraint if exists attendance_reviews_status_check;
alter table public.attendance_reviews add constraint attendance_reviews_status_check
  check (status in ('approved','pending','rejected','absent'));

update public.branches set name = 'Camp 1 – National Highway, San Pedro, Laguna' where id = 'branch-1';
update public.branches set name = 'Camp 2 – Chrysanthemum, San Pedro, Laguna' where id = 'branch-2';
update public.branches set name = 'Camp 3 – National Highway, Biñan, Laguna' where id = 'branch-3';
update public.branches set name = 'Camp 4 – Magsaysay, San Pedro, Laguna' where id = 'branch-4';
