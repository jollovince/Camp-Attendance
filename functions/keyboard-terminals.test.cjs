// The keyboard terminals added for a recording (202611210002/3) are removed again by
// 202611230001: no simulate_* functions, no keyboard devices, and every terminal applies
// the 5-minute duplicate limit.
const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {PGlite}=require('@electric-sql/pglite');

const migrations=['202611080001_attendance.sql','202611080002_employee_registration.sql','202611080003_hardware_enrollment.sql',
 '202611080004_cancel_enrollment.sql','202611080005_enrollment_ack.sql','202611210001_attendance_rules.sql',
 '202611210002_keyboard_terminals.sql','202611210003_keyboard_no_wait.sql','202611230001_remove_keyboard_terminals.sql'];

test('keyboard terminals are fully removed and the 5-minute limit applies everywhere',async()=>{
 const db=new PGlite();
 try{
  await db.exec(`create role anon; create role authenticated; create role service_role;
   create schema auth;
   create function auth.jwt() returns jsonb language sql stable as $$select coalesce(nullif(current_setting('request.jwt.claims',true),''),'{}')::jsonb$$;
   grant usage on schema auth to authenticated;
   create publication supabase_realtime;`);
  await db.exec(fs.readFileSync(`${__dirname}/../supabase/migrations/${migrations[0]}`,'utf8'));
  await db.exec(`insert into public.branches(id,name) values('branch-1','Branch 1'),('branch-2','Branch 2');
   insert into public.devices(id,name,branch_id,status) values('device-1','Real terminal','branch-1','active'),
    ('terminal-1','Branch 1 terminal','branch-1','active'),('terminal-2','Branch 2 terminal','branch-2','active');
   insert into private.device_credentials values('device-1',repeat('a',64)),('terminal-1',repeat('c',64)),('terminal-2',repeat('d',64));
   insert into public.employees(id,employee_code,full_name,branch_id,assigned_device_id,status,employment_type,rfid_uid,fingerprint_template_id)
    values('emp-1','E-1','Fictional employee','branch-1','device-1','active','full_time','A3 F0 70 33',1);`);
  for(const name of migrations.slice(1))await db.exec(fs.readFileSync(`${__dirname}/../supabase/migrations/${name}`,'utf8'));

  assert.deepEqual((await db.query('select id from public.devices order by id')).rows,[{id:'device-1'}]);
  assert.deepEqual((await db.query('select id from public.branches order by id')).rows,[{id:'branch-1'}]);
  assert.equal((await db.query(`select count(*)::int n from pg_proc where proname in ('simulate_scan','simulate_enrollment_step','is_owner')`)).rows[0].n,0);
  assert.equal((await db.query(`select count(*)::int n from information_schema.columns where table_name='devices' and column_name='simulated'`)).rows[0].n,0);
  const scan=id=>db.query(`select public.ingest_device_event('device-1',repeat('a',64),$1,'A3 F0 70 33',1) r`,[id]);
  assert.equal((await scan('one')).rows[0].r.entry,'time_in');
  assert.equal((await scan('two')).rows[0].r.ignored,'recent_scan');
 }finally{await db.close()}
});
