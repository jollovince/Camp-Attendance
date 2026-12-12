// Schedules, leaves, branch assignments and attendance approval (Last.docx).
export type ScheduleStatus = 'on_duty' | 'rest' | 'on_leave' | 'unscheduled';
export type Schedule = {employeeId: string; weekday: number; status: ScheduleStatus; start?: string; end?: string};
export type Leave = {id: string; employeeId: string; branchId: string; leaveType: string; startDate: string; endDate: string; days: number; reason: string; status: 'pending' | 'approved' | 'rejected'; recordedBy: string};
export type Assignment = {id: string; employeeId: string; branchId: string; startDate: string; endDate: string; reason: string};
export type Review = {employeeId: string; workDate: string; status: 'approved' | 'pending' | 'rejected' | 'absent'};

export const SCHEDULE_LABEL: Record<ScheduleStatus, string> = {on_duty: 'On Duty', rest: 'Rest', on_leave: 'On Leave', unscheduled: 'Unscheduled'};
export const WEEK = [1, 2, 3, 4, 5, 6, 0]; // Monday first
export const DAY_NAME = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
export const LEAVE_TYPES = ['Emergency Leave', 'Sick Leave', 'Vacation Leave', 'Maternity / Paternity Leave', 'Bereavement Leave', 'Other'];
// Default shift for a new on-duty day (Last.docx): Camp 1 5:00 PM - 3:30 AM, other camps 4:00 PM - 3:00 AM.
export const defaultShift = (branchId?: string) => branchId === 'branch-1' ? {start: '17:00', end: '03:30'} : {start: '16:00', end: '03:00'};

export const weekdayOf = (date: string) => new Date(`${date}T12:00:00+08:00`).getUTCDay();
export const addDays = (date: string, n: number) => { const d = new Date(`${date}T12:00:00+08:00`); d.setUTCDate(d.getUTCDate() + n); return d.toISOString().slice(0, 10); };
export const mondayOf = (date: string) => addDays(date, -((weekdayOf(date) + 6) % 7));
export const covers = (x: {startDate: string; endDate: string}, date: string) => x.startDate <= date && date <= x.endDate;
export const hhmm = (t?: string) => (t ?? '').slice(0, 5);
export function clock12(t?: string) {
  if (!t) return '';
  const [h, m] = t.split(':').map(Number);
  return `${(h % 12) || 12}:${String(m).padStart(2, '0')} ${h < 12 ? 'AM' : 'PM'}`;
}
export const fmtDate = (date: string) => new Intl.DateTimeFormat('en-PH', {month: 'long', day: 'numeric', year: 'numeric', timeZone: 'Asia/Manila'}).format(new Date(`${date}T12:00:00+08:00`));

export function assignmentOn(employeeId: string, date: string, assignments: Assignment[]) {
  return assignments.filter(a => a.employeeId === employeeId && covers(a, date)).sort((a, b) => b.startDate.localeCompare(a.startDate))[0];
}
// Approved leave first; a pending request still shows as "Pending / Leave".
export function leaveOn(employeeId: string, date: string, leaves: Leave[]) {
  const mine = leaves.filter(l => l.employeeId === employeeId && l.status !== 'rejected' && covers(l, date));
  return mine.find(l => l.status === 'approved') ?? mine[0];
}
// The employee's plan for the day. While lent to another branch, an on-duty day uses that branch's shift.
export function planOn(employeeId: string, date: string, schedules: Schedule[], assignedBranch?: string) {
  const plan = schedules.find(s => s.employeeId === employeeId && s.weekday === weekdayOf(date));
  if (!assignedBranch || plan?.status !== 'on_duty') return plan;
  const shift = defaultShift(assignedBranch);
  return {...plan, start: shift.start, end: shift.end};
}

export type DayResult = {status: string; statusKey: string; classification: string; classKey: string; shift?: string};
// Attendance status (approval) and classification for one employee on one work day.
export function classify(date: string, record: {timeIn: Date; timeOut?: Date} | undefined, plan: Schedule | undefined, leave: Leave | undefined, review: Review | undefined, now = new Date()): DayResult {
  const shift = plan?.status === 'on_duty' ? `${clock12(plan.start)} – ${clock12(plan.end)}` : undefined;
  if (leave?.status === 'approved') return {status: 'On Leave', statusKey: 'leave', classification: leave.leaveType, classKey: 'leave', shift};
  if (leave && !record) return {status: 'Pending / Leave', statusKey: 'pending', classification: 'Leave', classKey: 'leave', shift};
  if (!record) {
    if (plan?.status === 'on_duty') {
      // Not absent until the shift has started.
      const begins = plan.start ? new Date(`${date}T${hhmm(plan.start)}:00+08:00`) : undefined;
      if (begins && now < begins) return {status: 'Scheduled', statusKey: 'scheduled', classification: '—', classKey: 'none', shift};
      return {status: 'Absent', statusKey: 'absent', classification: 'Absent', classKey: 'absent', shift};
    }
    if (plan?.status === 'on_leave') return {status: 'On Leave', statusKey: 'leave', classification: 'On Leave', classKey: 'leave', shift};
    if (plan?.status === 'rest') return {status: 'Rest Day', statusKey: 'rest', classification: '—', classKey: 'none', shift};
    return {status: 'Unscheduled', statusKey: 'rest', classification: '—', classKey: 'none', shift};
  }
  const status = review?.status === 'approved' ? 'Present / Approved' : review?.status === 'rejected' ? 'Rejected' : review?.status === 'absent' ? 'Absent' : 'Pending';
  const statusKey = review?.status ?? 'pending';
  if (plan?.status !== 'on_duty' || !plan.start || !plan.end) return {status, statusKey, classification: 'Unscheduled', classKey: 'none', shift};
  const start = new Date(`${date}T${hhmm(plan.start)}:00+08:00`);
  const end = new Date(`${date}T${hhmm(plan.end)}:00+08:00`);
  if (end <= start) end.setUTCDate(end.getUTCDate() + 1);
  const minute = 60000;
  if (record.timeIn.getTime() > start.getTime() + 59000) return {status, statusKey, classification: 'Late', classKey: 'late', shift};
  if (!record.timeOut) return {status, statusKey, classification: 'No time out', classKey: 'none', shift};
  if (record.timeOut.getTime() < end.getTime() - 59000) return {status, statusKey, classification: 'Early Out', classKey: 'early', shift};
  if (record.timeOut.getTime() > end.getTime() + 15 * minute) return {status, statusKey, classification: 'Overtime', classKey: 'overtime', shift};
  return {status, statusKey, classification: 'On Time', classKey: 'ontime', shift};
}

export const fromSchedule = (r: Record<string, unknown>): Schedule => ({employeeId: String(r.employee_id), weekday: Number(r.weekday), status: r.status as ScheduleStatus, start: (r.shift_start as string) ?? undefined, end: (r.shift_end as string) ?? undefined});
export const fromLeave = (r: Record<string, unknown>): Leave => ({id: String(r.id), employeeId: String(r.employee_id), branchId: String(r.branch_id), leaveType: String(r.leave_type), startDate: String(r.start_date), endDate: String(r.end_date), days: Number(r.days), reason: String(r.reason ?? ''), status: r.status as Leave['status'], recordedBy: String(r.recorded_by ?? '')});
export const fromAssignment = (r: Record<string, unknown>): Assignment => ({id: String(r.id), employeeId: String(r.employee_id), branchId: String(r.branch_id), startDate: String(r.start_date), endDate: String(r.end_date), reason: String(r.reason ?? '')});
export const fromReview = (r: Record<string, unknown>): Review => ({employeeId: String(r.employee_id), workDate: String(r.work_date), status: r.status as Review['status']});
