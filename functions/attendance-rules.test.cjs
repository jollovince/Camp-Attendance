// Attendance rules (2026-11-21): time in/out, 5-minute duplicate limit, device capture time,
// duty at another branch, and the fresh-start reset script. Runs on embedded Postgres (PGlite).
const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {PGlite}=require('@electric-sql/pglite');

const migrations=['202611080001_attendance.sql','202611080002_employee_registration.sql','202611080003_hardware_enrollment.sql',
 '202611080004_cancel_enrollment.sql','202611080005_enrollment_ack.sql','202611210001_attendance_rules.sql'];

async function setup(){
 const db=new PGlite();
 await db.exec(`create role anon; create role authenticated; create role service_role;
  create schema auth;
  create function auth.jwt() returns jsonb language sql stable as $$select coalesce(nullif(current_setting('request.jwt.claims',true),''),'{}')::jsonb$$;
  grant usage on schema auth to authenticated;
  create publication supabase_realtime;`);
 // An employee that existed before the migration must keep working.
 await db.exec(fs.readFileSync(`${__dirname}/../supabase/migrations/${migrations[0]}`,'utf8'));
 await db.exec(`insert into public.branches(id,name) values('a','Branch A'),('b','Branch B');
  insert into public.devices(id,name,branch_id,status) values('device-1','Terminal A','a','active'),('device-2','Terminal B','b','active');
  insert into private.device_credentials values('device-1',repeat('a',64)),('device-2',repeat('b',64));
  insert into public.employees(id,employee_code,full_name,branch_id,assigned_device_id,status,employment_type,rfid_uid,fingerprint_template_id)
   values('emp-1','E-1','Fictional employee','a','device-1','active','full_time','A3 F0 70 33',1);
  insert into public.user_profiles values('leader-a','team_leader',array['a'],true),('leader-b','team_leader',array['b'],true),('owner','owner','{}',true);`);
 for(const name of migrations.slice(1))await db.exec(fs.readFileSync(`${__dirname}/../supabase/migrations/${name}`,'utf8'));
 return db;
}
const asUser=async(db,sub,operation)=>{
 await db.query(`select set_config('request.jwt.claims',$1,false)`,[JSON.stringify({sub,iss:'https://securetoken.google.com/camp-attendance-d0d37',aud:'camp-attendance-d0d37',role:'authenticated'})]);
 await db.exec('set role authenticated');
 try{return await operation()}finally{await db.exec('reset role')}
};

test('time in / time out, 5-minute limit and capture time',async()=>{
 const db=await setup();
 try{
  const ingest=async(event,capturedAt=null,device='device-1',uid='A3 F0 70 33',finger=1)=>(await db.query(
   `select public.ingest_device_event($1,$2,$3,$4,$5,$6) as r`,[device,(device==='device-1'?'a':'b').repeat(64),event,uid,finger,capturedAt])).rows[0].r;
  const t=s=>Math.floor(Date.parse(s)/1000);
  const morning=new Date(Date.now()-60*60*1000); // an hour ago, inside the plausible window
  const base=Math.floor(morning.getTime()/1000);

  assert.equal((await ingest('ev-1',base)).entry,'time_in');
  const dup=await ingest('ev-2',base+120); // 2 minutes later: not recorded
  assert.equal(dup.status,200); assert.equal(dup.ignored,'recent_scan');
  assert.equal((await ingest('ev-2',base+120)).ignored,'recent_scan'); // retry of the same ignored event
  assert.equal((await ingest('ev-3',base+10*60)).entry,'time_out');
  assert.equal((await ingest('ev-4',base+20*60)).entry,'time_out');
  assert.equal((await db.query('select count(*)::int n from public.attendance_events')).rows[0].n,3);
  assert.equal((await ingest('ev-1',base)).duplicate,true); // same event id = idempotent receipt

  const day=(await db.query(`select scans, time_in, time_out from public.daily_attendance where employee_id='emp-1'`)).rows;
  // All three scans fall on one Manila day unless the test runs right around midnight.
  if(day.length===1){
   assert.equal(day[0].scans,3);
   assert.equal(Math.floor(new Date(day[0].time_in).getTime()/1000),base);
   assert.equal(Math.floor(new Date(day[0].time_out).getTime()/1000),base+20*60);
  }
  // Implausible device time (far past) falls back to server time; no capture time stored.
  const r=await ingest('ev-5',t('2024-01-01T00:00:00Z'));
  assert.equal(r.status,201);
  assert.equal((await db.query(`select captured_at from public.attendance_events where event_id='ev-5'`)).rows[0].captured_at,null);
  // Unknown card is still rejected.
  assert.equal((await ingest('ev-6',null,'device-1','DE AD BE EF',9)).status,403);
 }finally{await db.close()}
});

test('duty at another branch: enroll at a second terminal, scan there, both branches see it',async()=>{
 const db=await setup();
 try{
  // Leader of branch B cannot enroll a branch A employee; the owner can.
  await assert.rejects(asUser(db,'leader-b',()=>db.query(`select public.start_employee_enrollment('emp-1','device-2')`)));
  const job=(await asUser(db,'owner',()=>db.query(`select (public.start_employee_enrollment('emp-1','device-2')).id`))).rows[0].id;
  const done=(await db.query(`select public.device_enrollment('device-2',repeat('b',64),$1,'completed','11 22 33 44',5) r`,[job])).rows[0].r;
  assert.equal(done.state,'completed');
  assert.equal((await db.query(`select count(*)::int n from public.employee_credentials where employee_id='emp-1'`)).rows[0].n,2);
  // Second enrollment at the same terminal is refused.
  await assert.rejects(asUser(db,'owner',()=>db.query(`select public.start_employee_enrollment('emp-1','device-2')`)));

  const r=(await db.query(`select public.ingest_device_event('device-2',repeat('b',64),'visit-1','11 22 33 44',5) r`)).rows[0].r;
  assert.equal(r.status,201);
  const row=(await db.query(`select branch_id, home_branch_id from public.attendance_events where event_id='visit-1'`)).rows[0];
  assert.deepEqual(row,{branch_id:'b',home_branch_id:'a'});
  // The home card does not work at the other terminal (each terminal has its own credential).
  assert.equal((await db.query(`select public.ingest_device_event('device-2',repeat('b',64),'visit-2','A3 F0 70 33',1) r`)).rows[0].r.status,403);

  const seenByA=(await asUser(db,'leader-a',()=>db.query(`select event_id from public.attendance_events`))).rows.length;
  const seenByB=(await asUser(db,'leader-b',()=>db.query(`select event_id from public.attendance_events`))).rows.length;
  assert.equal(seenByA,1); assert.equal(seenByB,1);
  assert.equal((await asUser(db,'leader-b',()=>db.query(`select full_name from public.employees where id='emp-1'`))).rows.length,1);
  assert.equal((await asUser(db,'leader-b',()=>db.query(`select * from public.daily_attendance`))).rows.length,1);
 }finally{await db.close()}
});

test('new employee: register, enroll at the home terminal, then scan',async()=>{
 const db=await setup();
 try{
  const id=(await asUser(db,'leader-a',()=>db.query(`select (public.register_employee('New Hire',25,'Barista','device-1','part_time')).id`))).rows[0].id;
  const job=(await asUser(db,'leader-a',()=>db.query(`select (public.start_employee_enrollment($1)).id`,[id]))).rows[0].id;
  // Card or finger already used at this terminal is a conflict.
  const clash=(await db.query(`select public.device_enrollment('device-1',repeat('a',64),$1,'completed','A3 F0 70 33',7) r`,[job])).rows[0].r;
  assert.equal(clash.state,'failed');
  const job2=(await asUser(db,'leader-a',()=>db.query(`select (public.start_employee_enrollment($1)).id`,[id]))).rows[0].id;
  assert.equal((await db.query(`select public.device_enrollment('device-1',repeat('a',64),$1,'completed','55 66 77 88',7) r`,[job2])).rows[0].r.state,'completed');
  const employee=(await db.query(`select status, rfid_uid from public.employees where id=$1`,[id])).rows[0];
  assert.deepEqual(employee,{status:'active',rfid_uid:'55 66 77 88'});
  const r=(await db.query(`select public.ingest_device_event('device-1',repeat('a',64),'new-1','55 66 77 88',7) r`)).rows[0].r;
  assert.equal(r.status,201); assert.equal(r.entry,'time_in');
  // Already enrolled at home: a second home enrollment is refused.
  await assert.rejects(asUser(db,'leader-a',()=>db.query(`select public.start_employee_enrollment($1)`,[id])));
 }finally{await db.close()}
});

test('fresh-start reset removes people and attendance but keeps terminals and admins',async()=>{
 const db=await setup();
 try{
  await db.query(`select public.ingest_device_event('device-1',repeat('a',64),'ev-1','A3 F0 70 33',1)`);
  await db.exec(fs.readFileSync(`${__dirname}/../supabase/reset_attendance_data.sql`,'utf8'));
  for(const table of ['public.attendance_events','public.employees','public.employee_credentials','public.enrollment_jobs'])
   assert.equal((await db.query(`select count(*)::int n from ${table}`)).rows[0].n,0,table);
  assert.equal((await db.query(`select count(*)::int n from public.devices`)).rows[0].n,2);
  assert.equal((await db.query(`select count(*)::int n from private.device_credentials`)).rows[0].n,2);
  assert.equal((await db.query(`select count(*)::int n from public.user_profiles`)).rows[0].n,3);
 }finally{await db.close()}
});

test('request parser accepts an optional capturedAt and rejects anything else extra',async()=>{
 const {parseScan}=await import('../supabase/functions/_shared/validation.ts');
 const valid={version:1,deviceId:'device-1',eventId:'event-1',rfidUid:'A3 F0 70 33',fingerprintTemplateId:1};
 assert.deepEqual(parseScan(valid),valid);
 assert.deepEqual(parseScan({...valid,capturedAt:1763700000}),{...valid,capturedAt:1763700000});
 for(const extra of [{capturedAt:'1763700000'},{capturedAt:12},{capturedAt:1.5},{branchId:'spoofed'}])assert.throws(()=>parseScan({...valid,...extra}));
});
