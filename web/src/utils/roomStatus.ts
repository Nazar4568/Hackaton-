// One line about a bookable room for the panel: "Free until 16:00", "In use until 15:00".
import type { BookableStatus, Slot } from '../api/types';
import { hhmm } from './time';

/** The booking that covers `now`, and the first one that starts later today. */
function around(slots: Slot[], now: Date) {
  const sorted = [...slots].sort((a, b) => a.start.localeCompare(b.start));
  const current = sorted.find((s) => new Date(s.start) <= now && now < new Date(s.end));
  const next = sorted.find((s) => new Date(s.start) > now);
  return { current, next };
}

/** End of the current booking, following bookings that start right when it ends. */
function busyUntil(slots: Slot[], from: Slot): Date {
  let end = new Date(from.end);
  for (;;) {
    const touching = slots.find((s) => new Date(s.start).getTime() === end.getTime());
    if (!touching) return end;
    end = new Date(touching.end);
  }
}

export function bookableStatusLine(status: BookableStatus, todaySlots: Slot[], now: Date): string {
  const { current, next } = around(todaySlots, now);
  switch (status) {
    case 'free':
      return next ? `Free until ${hhmm(next.start)}` : 'Free for the rest of the day';
    case 'booked':
      return current ? `Booked until ${hhmm(busyUntil(todaySlots, current))}` : 'Booked';
    case 'in_use':
      return current ? `In use until ${hhmm(busyUntil(todaySlots, current))}` : 'In use';
    case 'checking':
      return 'Checking the room';
    case 'offline':
      if (current) return `Booked until ${hhmm(busyUntil(todaySlots, current))}`;
      return next ? `Free until ${hhmm(next.start)}` : 'Free for the rest of the day';
  }
}
