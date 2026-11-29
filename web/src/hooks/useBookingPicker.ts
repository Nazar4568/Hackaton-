// Choice of day, start slot and duration in the room panel, with what is still possible.
import { useEffect, useMemo, useState } from 'react';
import type { Slot } from '../api/types';
import { DURATIONS_MIN, MAX_BOOKING_MIN, SHORT_SLOT_HINT_MIN, SLOT_MIN } from '../config/constants';
import { addDays, addMinutes, daySlots, minutesBetween, slotFloor } from '../utils/time';

export type SlotOption = { start: Date; taken: boolean; isNow: boolean };

function overlaps(taken: Slot[], start: Date, end: Date): boolean {
  return taken.some((t) => new Date(t.start) < end && new Date(t.end) > start);
}

export function useBookingPicker(taken: Slot[], now: Date, day: Date) {
  const [start, setStart] = useState<Date | null>(null);
  const [duration, setDuration] = useState(60);

  const dayEnd = addDays(day, 1);
  const currentSlot = slotFloor(now);

  const slots: SlotOption[] = useMemo(
    () =>
      daySlots(day, now).map((s) => ({
        start: s,
        taken: overlaps(taken, s, addMinutes(s, SLOT_MIN)),
        isNow: s.getTime() === currentSlot.getTime(),
      })),
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [day.getTime(), currentSlot.getTime(), taken],
  );

  const durationOk = (min: number) =>
    start !== null && min <= MAX_BOOKING_MIN && addMinutes(start, min) <= dayEnd && !overlaps(taken, start, addMinutes(start, min));

  // Keep the choice valid: first free slot by default, and the longest duration that still fits.
  useEffect(() => {
    const free = slots.filter((s) => !s.taken);
    if (!start || !free.some((s) => s.start.getTime() === start.getTime())) {
      setStart(free[0]?.start ?? null);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [slots]);

  useEffect(() => {
    if (start && !durationOk(duration)) {
      const fit = [...DURATIONS_MIN].reverse().find((d) => d <= duration && durationOk(d)) ?? DURATIONS_MIN.find(durationOk);
      if (fit) setDuration(fit);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [start, taken]);

  const end = start ? addMinutes(start, duration) : null;

  // Booking only the running slot when it is almost over: offer to take the next one too.
  const minutesLeft = Math.ceil(minutesBetween(now, addMinutes(currentSlot, SLOT_MIN)));
  const longerEnd = addMinutes(currentSlot, 2 * SLOT_MIN);
  const shortSlot =
    start !== null &&
    start.getTime() === currentSlot.getTime() &&
    duration === SLOT_MIN &&
    minutesLeft < SHORT_SLOT_HINT_MIN &&
    longerEnd <= dayEnd &&
    !overlaps(taken, start, longerEnd)
      ? { minutesLeft, until: longerEnd }
      : null;

  return {
    slots,
    start,
    setStart,
    duration,
    setDuration,
    durationOk,
    end,
    shortSlot,
  };
}
