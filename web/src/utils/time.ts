// Time helpers. The API is in UTC, the UI shows local time.
import { SLOT_MIN } from '../config/constants';

export function hhmm(t: string | Date): string {
  return new Date(t).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', hour12: false });
}

export function dayLabel(t: string | Date): string {
  return new Date(t).toLocaleDateString([], { weekday: 'short', day: 'numeric', month: 'short' });
}

export function addMinutes(d: Date, min: number): Date {
  return new Date(d.getTime() + min * 60_000);
}

export function minutesBetween(a: Date, b: Date): number {
  return (b.getTime() - a.getTime()) / 60_000;
}

/** Start of the slot that contains t. */
export function slotFloor(t: Date): Date {
  const d = new Date(t);
  d.setSeconds(0, 0);
  d.setMinutes(d.getMinutes() - (d.getMinutes() % SLOT_MIN));
  return d;
}

/** Local midnight of the day of t. */
export function startOfDay(t: Date): Date {
  return new Date(t.getFullYear(), t.getMonth(), t.getDate());
}

export function addDays(d: Date, days: number): Date {
  return new Date(d.getFullYear(), d.getMonth(), d.getDate() + days);
}

export function sameDay(a: Date, b: Date): boolean {
  return a.getFullYear() === b.getFullYear() && a.getMonth() === b.getMonth() && a.getDate() === b.getDate();
}

/** yyyy-mm-dd of a local date, for <input type="date">. */
export function dateValue(d: Date): string {
  const p = (n: number) => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())}`;
}

export function fromDateValue(value: string): Date {
  const [y, m, d] = value.split('-').map(Number);
  return new Date(y, m - 1, d);
}

/** Slot starts of a local day that are not over yet. */
export function daySlots(day: Date, now: Date): Date[] {
  const first = slotFloor(now);
  const out: Date[] = [];
  for (let t = startOfDay(day), end = addDays(day, 1); t < end; t = addMinutes(t, SLOT_MIN)) {
    if (t >= first) out.push(t);
  }
  return out;
}

/** "23 min", "1 h 5 min". */
export function durationText(minutes: number): string {
  const m = Math.max(0, Math.round(minutes));
  if (m < 60) return `${m} min`;
  const h = Math.floor(m / 60);
  return m % 60 ? `${h} h ${m % 60} min` : `${h} h`;
}

/** "today 09:12", "yesterday 18:40", "Mon 3 Dec 09:12". */
export function relativeDayTime(t: string | Date, now = new Date()): string {
  const d = new Date(t);
  if (sameDay(d, now)) return `today ${hhmm(d)}`;
  if (sameDay(d, addDays(now, -1))) return `yesterday ${hhmm(d)}`;
  return `${dayLabel(d)} ${hhmm(d)}`;
}
