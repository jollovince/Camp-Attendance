-- Fresh-start reset requested by the user on 2026-11-21. NOT a migration: run once, by hand.
-- Deletes every employee, credential, enrollment job and attendance record.
-- Keeps branches, terminals (devices + device credentials) and administrator profiles,
-- so the ESP32 token and website logins keep working.
-- Run only after 202611210001_attendance_rules.sql (it needs employee_credentials).
begin;
delete from public.attendance_events;
delete from public.enrollment_jobs;
delete from public.employee_credentials;
delete from private.employee_registration_audit;
delete from public.employees;
update public.devices set last_seen_at = null;
commit;
