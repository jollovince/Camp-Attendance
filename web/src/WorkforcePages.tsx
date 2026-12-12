import {useState, type FormEvent} from 'react';
import {supabase} from './supabase';
import {branchName} from './branches';
import {type Assignment, type Leave, type Schedule, type ScheduleStatus, DAY_NAME, LEAVE_TYPES, SCHEDULE_LABEL, WEEK, addDays, assignmentOn, covers, defaultShift, fmtDate, hhmm, mondayOf} from './workforce';

export type Person = {id: string; fullName?: string; branchId?: string; position?: string; employmentType?: string};
type Common = {employees: Person[]; branchIds: string[]; today: string; onChanged: () => void};
const errorText = (e: unknown) => (e as {message?: string}).message ?? 'Saving failed. Please try again.';
const nameOf = (people: Person[], id: string) => people.find(p => p.id === id)?.fullName ?? id;

// ------------------------------------------------------------------ Employee schedule
export function SchedulePage({employees, branchIds, today, onChanged, schedules, leaves, assignments}: Common & {schedules: Schedule[]; leaves: Leave[]; assignments: Assignment[]}) {
  const [branch, setBranch] = useState(branchIds[0] ?? 'branch-1');
  const [filters, setFilters] = useState<Record<number, string>>({});
  const [busy, setBusy] = useState(''), [error, setError] = useState('');
  const monday = mondayOf(today), weekDates = WEEK.map((_, i) => addDays(monday, i));
  // Permanent staff of the branch, plus staff assigned to it during this week.
  const lent = (id: string) => weekDates.map(d => assignmentOn(id, d, assignments)).find(a => a);
  const people = employees.filter(e => e.branchId === branch || weekDates.some(d => assignmentOn(e.id, d, assignments)?.branchId === branch));
  const plan = (id: string, wd: number) => schedules.find(s => s.employeeId === id && s.weekday === wd);
  const statusOf = (id: string, wd: number): ScheduleStatus => leaves.some(l => l.employeeId === id && l.status === 'approved' && covers(l, weekDates[WEEK.indexOf(wd)])) ? 'on_leave' : plan(id, wd)?.status ?? 'unscheduled';
  const shiftOf = (p: Person) => { const s = schedules.find(x => x.employeeId === p.id && x.status === 'on_duty'); return s ? {start: hhmm(s.start), end: hhmm(s.end)} : defaultShift(p.branchId); };
  const shown = people.filter(p => WEEK.every(wd => !filters[wd] || filters[wd] === 'all' || statusOf(p.id, wd) === filters[wd]));

  async function setDay(p: Person, wd: number, status: ScheduleStatus) {
    if (!supabase) return; setBusy(`${p.id}-${wd}`); setError('');
    const shift = shiftOf(p);
    const {error} = await supabase.from('employee_schedules').upsert({employee_id: p.id, weekday: wd, status, shift_start: status === 'on_duty' ? shift.start : null, shift_end: status === 'on_duty' ? shift.end : null, updated_at: new Date().toISOString()});
    setBusy(''); if (error) setError(errorText(error)); else onChanged();
  }
  async function setShift(p: Person, which: 'start' | 'end', value: string) {
    if (!supabase || !value) return; setBusy(`${p.id}-shift`); setError('');
    const s = {...shiftOf(p), [which]: value};
    const days = WEEK.filter(wd => statusOf(p.id, wd) === 'on_duty');
    const {error} = days.length ? await supabase.from('employee_schedules').upsert(days.map(wd => ({employee_id: p.id, weekday: wd, status: 'on_duty', shift_start: s.start, shift_end: s.end, updated_at: new Date().toISOString()}))) : {error: null};
    setBusy(''); if (error) setError(errorText(error)); else onChanged();
  }
  async function setAll(wd: number, status: ScheduleStatus) {
    if (!supabase || !people.length) return; setBusy(`all-${wd}`); setError('');
    const {error} = await supabase.from('employee_schedules').upsert(people.map(p => { const s = shiftOf(p); return {employee_id: p.id, weekday: wd, status, shift_start: status === 'on_duty' ? s.start : null, shift_end: status === 'on_duty' ? s.end : null, updated_at: new Date().toISOString()}; }));
    setBusy(''); if (error) setError(errorText(error)); else onChanged();
  }

  return <section className="panel schedule">
    <div className="panelhead"><div><h2>Employee schedule · {branchName(branch)}</h2><p>Each employee has an individual schedule for every day. Week of {fmtDate(monday)}.</p></div>
      <label className="inline-select">Select branch<select value={branch} onChange={e => {setBranch(e.target.value); setFilters({});}}>{branchIds.map(id => <option key={id} value={id}>{branchName(id)}</option>)}</select></label></div>
    {error && <div className="error" role="alert">{error}</div>}
    <div className="tablewrap"><table className="schedule-table"><thead><tr><th>EMPLOYEE NAME</th><th>SHIFT</th>{WEEK.map((wd, i) => <th key={wd}>{DAY_NAME[wd].toUpperCase()}<small>{fmtDate(weekDates[i]).replace(/, \d{4}$/, '')}</small>
      <select aria-label={`Filter ${DAY_NAME[wd]}`} className="day-filter" value={filters[wd] ?? 'all'} onChange={e => setFilters({...filters, [wd]: e.target.value})}><option value="all">All</option>{Object.entries(SCHEDULE_LABEL).map(([k, v]) => <option key={k} value={k}>{v}</option>)}</select></th>)}</tr></thead>
      <tbody>{shown.map(p => { const s = shiftOf(p), away = lent(p.id); return <tr key={p.id}>
        <td><strong>{p.fullName}</strong><small>{p.position ?? ''}</small>{p.branchId !== branch && <small className="visiting">Assigned from {branchName(p.branchId)}</small>}{p.branchId === branch && away && away.branchId !== branch && <small className="visiting">Assigned to {branchName(away.branchId)} ({fmtDate(away.startDate).replace(/, \d{4}$/, '')} – {fmtDate(away.endDate).replace(/, \d{4}$/, '')})</small>}</td>
        <td className="shift-cell"><input type="time" aria-label={`${p.fullName} shift start`} value={s.start} disabled={busy === `${p.id}-shift`} onChange={e => void setShift(p, 'start', e.target.value)}/><span>to</span><input type="time" aria-label={`${p.fullName} shift end`} value={s.end} disabled={busy === `${p.id}-shift`} onChange={e => void setShift(p, 'end', e.target.value)}/></td>
        {WEEK.map((wd, i) => { const st = statusOf(p.id, wd), leave = leaves.find(l => l.employeeId === p.id && l.status === 'approved' && covers(l, weekDates[i])); return <td key={wd}>
          {leave ? <><span className="sched sched-on_leave leave-chip">On Leave</span><small className="leave-tag">{leave.leaveType}</small></>
            : <select className={`sched sched-${st}`} aria-label={`${p.fullName} ${DAY_NAME[wd]}`} value={st} disabled={busy === `${p.id}-${wd}`} onChange={e => void setDay(p, wd, e.target.value as ScheduleStatus)}>{Object.entries(SCHEDULE_LABEL).map(([k, v]) => <option key={k} value={k}>{v}</option>)}</select>}</td>; })}
      </tr>; })}</tbody>
      <tfoot><tr><td colSpan={2}><small>Set the whole day for everyone shown</small></td>{WEEK.map(wd => <td key={wd}><select aria-label={`Set all ${DAY_NAME[wd]}`} value="" disabled={busy === `all-${wd}` || !people.length} onChange={e => e.target.value && void setAll(wd, e.target.value as ScheduleStatus)}><option value="">Set all…</option>{Object.entries(SCHEDULE_LABEL).map(([k, v]) => <option key={k} value={k}>{v}</option>)}</select></td>)}</tr></tfoot>
    </table>{!shown.length && <div className="empty">No employees match this branch and filter.</div>}</div>
    <div className="panelfoot"><span>An approved leave overrides the schedule on its dates. Shift times apply to every On Duty day of that employee.</span></div>
  </section>;
}

// ------------------------------------------------------------------ Leave
export function LeavePage({employees, branchIds, today, onChanged, leaves}: Common & {leaves: Leave[]}) {
  const [open, setOpen] = useState(false), [busy, setBusy] = useState(false), [error, setError] = useState('');
  const [employee, setEmployee] = useState(''), [start, setStart] = useState(today), [end, setEnd] = useState(today), [filter, setFilter] = useState('all');
  const person = employees.find(e => e.id === employee);
  const days = start && end && end >= start ? Math.round((new Date(end).getTime() - new Date(start).getTime()) / 86400000) + 1 : 0;
  const people = employees.filter(e => !e.branchId || branchIds.includes(e.branchId));
  const shown = leaves.filter(l => filter === 'all' || l.status === filter).sort((a, b) => b.startDate.localeCompare(a.startDate));

  async function save(e: FormEvent<HTMLFormElement>) {
    e.preventDefault(); if (!supabase || !person) return; const data = new FormData(e.currentTarget); setBusy(true); setError('');
    const {error} = await supabase.from('employee_leaves').insert({employee_id: person.id, branch_id: person.branchId, leave_type: String(data.get('type')), start_date: start, end_date: end, reason: String(data.get('reason') ?? '').trim(), status: String(data.get('status'))});
    setBusy(false); if (error) { setError(errorText(error)); return; } setOpen(false); setEmployee(''); onChanged();
  }
  async function setStatus(l: Leave, status: string) { if (!supabase) return; setError(''); const {error} = await supabase.from('employee_leaves').update({status}).eq('id', l.id); if (error) setError(errorText(error)); else onChanged(); }
  async function remove(l: Leave) { if (!supabase || !confirm(`Delete the ${l.leaveType} of ${nameOf(employees, l.employeeId)}?`)) return; const {error} = await supabase.from('employee_leaves').delete().eq('id', l.id); if (error) setError(errorText(error)); else onChanged(); }

  return <>
    <section className="panel registration"><div className="panelhead"><div><h2>Record a leave</h2><p>When an employee asks for leave, the administrator enters the details here.</p></div><button className="primary" onClick={() => {setOpen(!open); setError('');}}>{open ? 'Close form' : 'Add leave'}</button></div>
      {open && <form className="employee-form" onSubmit={save}>
        <label>Employee name<select required value={employee} onChange={e => setEmployee(e.target.value)}><option value="" disabled>Select employee</option>{people.map(p => <option key={p.id} value={p.id}>{p.fullName}</option>)}</select></label>
        <label>Permanent branch<input readOnly value={person ? branchName(person.branchId) : ''} placeholder="Filled from the employee"/></label>
        <label>Leave type<select name="type" required defaultValue="Emergency Leave">{LEAVE_TYPES.map(t => <option key={t}>{t}</option>)}</select></label>
        <label>Start date<input type="date" required value={start} onChange={e => {setStart(e.target.value); if (end < e.target.value) setEnd(e.target.value);}}/></label>
        <label>End date<input type="date" required min={start} value={end} onChange={e => setEnd(e.target.value)}/></label>
        <label>Number of days<input readOnly value={days ? `${days} day${days > 1 ? 's' : ''}` : ''}/></label>
        <label className="wide">Reason<input name="reason" maxLength={300} placeholder="e.g. Personal emergency"/></label>
        <label>Status<select name="status" defaultValue="approved"><option value="approved">Approved</option><option value="pending">Pending</option><option value="rejected">Rejected</option></select></label>
        <label>Recorded by<input readOnly value="Admin (your account)"/></label>
        {error && <div className="error" role="alert">{error}</div>}
        <button className="primary" disabled={busy || !person || !days}>{busy ? 'Saving leave…' : 'Save leave'}</button>
      </form>}
    </section>
    <section className="panel"><div className="panelhead"><div><h2>Leave records</h2><p>Approved leave shows as On Leave in the schedule and in daily attendance.</p></div><label className="inline-select">Status<select value={filter} onChange={e => setFilter(e.target.value)}><option value="all">All</option><option value="approved">Approved</option><option value="pending">Pending</option><option value="rejected">Rejected</option></select></label></div>
      {!open && error && <div className="error" role="alert">{error}</div>}
      <div className="tablewrap"><table><thead><tr><th>EMPLOYEE NAME</th><th>PERMANENT BRANCH</th><th>LEAVE TYPE</th><th>START DATE</th><th>END DATE</th><th>DAYS</th><th>REASON</th><th>STATUS</th><th>RECORDED BY</th><th></th></tr></thead>
        <tbody>{shown.map(l => <tr key={l.id}><td><strong>{nameOf(employees, l.employeeId)}</strong></td><td>{branchName(l.branchId)}</td><td>{l.leaveType}</td><td>{fmtDate(l.startDate)}</td><td>{fmtDate(l.endDate)}</td><td className="mono">{l.days} day{l.days > 1 ? 's' : ''}</td><td>{l.reason || '—'}</td>
          <td><select className={`status-select st-${l.status}`} value={l.status} onChange={e => void setStatus(l, e.target.value)}><option value="approved">Approved</option><option value="pending">Pending</option><option value="rejected">Rejected</option></select></td><td>{l.recordedBy}</td><td><button className="textbutton" onClick={() => void remove(l)}>Delete</button></td></tr>)}</tbody></table>
        {!shown.length && <div className="empty">No leave records.</div>}</div>
    </section>
  </>;
}

// ------------------------------------------------------------------ Branch assignment
export function AssignmentPage({employees, branchIds, today, onChanged, assignments}: Common & {assignments: Assignment[]}) {
  const [open, setOpen] = useState(false), [busy, setBusy] = useState(false), [error, setError] = useState('');
  const [employee, setEmployee] = useState(''), [start, setStart] = useState(today), [end, setEnd] = useState(today);
  const person = employees.find(e => e.id === employee);
  const shown = [...assignments].sort((a, b) => b.startDate.localeCompare(a.startDate));
  async function save(e: FormEvent<HTMLFormElement>) {
    e.preventDefault(); if (!supabase || !person) return; const data = new FormData(e.currentTarget); setBusy(true); setError('');
    const {error} = await supabase.from('branch_assignments').insert({employee_id: person.id, branch_id: String(data.get('branch')), start_date: start, end_date: end, reason: String(data.get('reason') ?? '').trim()});
    setBusy(false); if (error) { setError(errorText(error)); return; } setOpen(false); setEmployee(''); onChanged();
  }
  async function remove(a: Assignment) { if (!supabase || !confirm(`Remove the assignment of ${nameOf(employees, a.employeeId)} to ${branchName(a.branchId)}?`)) return; const {error} = await supabase.from('branch_assignments').delete().eq('id', a.id); if (error) setError(errorText(error)); else onChanged(); }
  return <>
    <section className="panel registration"><div className="panelhead"><div><h2>Assign an employee to another branch</h2><p>When a branch lacks staff, assign an employee from another branch for a date range. Their permanent branch stays the same.</p></div><button className="primary" onClick={() => {setOpen(!open); setError('');}}>{open ? 'Close form' : 'Add assignment'}</button></div>
      {open && <form className="employee-form" onSubmit={save}>
        <label>Employee name<select required value={employee} onChange={e => setEmployee(e.target.value)}><option value="" disabled>Select employee</option>{employees.map(p => <option key={p.id} value={p.id}>{p.fullName}</option>)}</select></label>
        <label>Permanent branch<input readOnly value={person ? branchName(person.branchId) : ''} placeholder="Filled from the employee"/></label>
        <label>Assign to branch<select name="branch" required defaultValue=""><option value="" disabled>Select branch</option>{branchIds.filter(id => id !== person?.branchId).map(id => <option key={id} value={id}>{branchName(id)}</option>)}</select></label>
        <label>Start date<input type="date" required value={start} onChange={e => {setStart(e.target.value); if (end < e.target.value) setEnd(e.target.value);}}/></label>
        <label>End date<input type="date" required min={start} value={end} onChange={e => setEnd(e.target.value)}/></label>
        <label className="wide">Reason<input name="reason" maxLength={300} placeholder="e.g. Covering for an employee on leave"/></label>
        {error && <div className="error" role="alert">{error}</div>}
        <button className="primary" disabled={busy || !person}>{busy ? 'Saving…' : 'Save assignment'}</button>
        <p className="enrollment-note">To scan at the other branch, the employee must also be enrolled on that branch's terminal (Employees → Enroll at another branch).</p>
      </form>}
    </section>
    <section className="panel"><div className="panelhead"><div><h2>Branch assignments</h2><p>Assigned employees appear in that branch's schedule and daily attendance for the dates below.</p></div></div>
      {!open && error && <div className="error" role="alert">{error}</div>}
      <div className="tablewrap"><table><thead><tr><th>EMPLOYEE NAME</th><th>PERMANENT BRANCH</th><th>ASSIGNED TO</th><th>START DATE</th><th>END DATE</th><th>REASON</th><th>STATE</th><th></th></tr></thead>
        <tbody>{shown.map(a => { const p = employees.find(e => e.id === a.employeeId); const state = covers(a, today) ? 'Active today' : a.endDate < today ? 'Finished' : 'Upcoming'; return <tr key={a.id}><td><strong>{p?.fullName ?? a.employeeId}</strong></td><td>{branchName(p?.branchId)}</td><td>{branchName(a.branchId)}</td><td>{fmtDate(a.startDate)}</td><td>{fmtDate(a.endDate)}</td><td>{a.reason || '—'}</td><td><span className={`badge ${state === 'Active today' ? 'st-approved' : ''}`}>{state}</span></td><td><button className="textbutton" onClick={() => void remove(a)}>Remove</button></td></tr>; })}</tbody></table>
        {!shown.length && <div className="empty">No branch assignments yet.</div>}</div>
    </section>
  </>;
}
