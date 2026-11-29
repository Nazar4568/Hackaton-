// Time helpers. The API is in UTC, the UI shows local time. Slots are 30 min (API.md section 1).

export const SLOT_MIN = 30;
export const MAX_BOOKING_MIN = 240;
export const HORIZON_DAYS = 14;
// Less than this left in the running slot: suggest booking the next slot too (same as the no-show window).
export const SHORT_SLOT_HINT_MIN = 15;

export function hhmm(iso: string | Date): string {
  return new Date(iso).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
}

export function dayLabel(iso: string | Date): string {
  return new Date(iso).toLocaleDateString([], { weekday: 'short', day: 'numeric', month: 'short' });
}

/** yyyy-mm-dd of a local date, for <input type="date">. */
export function dateValue(d: Date): string {
  const p = (n: number) => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())}`;
}

/** Local midnight of a yyyy-mm-dd value. */
export function localDay(value: string): Date {
  const [y, m, d] = value.split('-').map(Number);
  return new Date(y, m - 1, d);
}

export function addMinutes(d: Date, min: number): Date {
  return new Date(d.getTime() + min * 60_000);
}

/** Start of the slot that contains t. */
export function slotFloor(t: Date): Date {
  const d = new Date(t);
  d.setSeconds(0, 0);
  d.setMinutes(d.getMinutes() - (d.getMinutes() % SLOT_MIN));
  return d;
}

/** All slot starts of a local day that are not over yet. */
export function daySlots(day: Date, now: Date): Date[] {
  const first = slotFloor(now);
  const out: Date[] = [];
  for (let t = new Date(day), end = addMinutes(day, 24 * 60); t < end; t = addMinutes(t, SLOT_MIN)) {
    if (t >= first) out.push(t);
  }
  return out;
}
