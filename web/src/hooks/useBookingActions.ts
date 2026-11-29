import { useCallback, useState } from 'react';
import { api } from '../api/endpoints';
import type { Booking } from '../api/types';
import { NO_SHOW_MIN } from '../config/constants';
import { errorMessage } from '../utils/errors';
import { hhmm } from '../utils/time';
import { useAppData } from './useAppData';
import { useToast } from './useToast';

/** Booking actions with a toast and an immediate refresh of the shared data. */
export function useBookingActions() {
  const { refresh } = useAppData();
  const { push } = useToast();
  const [busy, setBusy] = useState(false);

  const run = useCallback(
    async (action: () => Promise<Booking>, success: (b: Booking) => string): Promise<Booking | null> => {
      setBusy(true);
      try {
        const b = await action();
        push(success(b), 'success');
        return b;
      } catch (e) {
        push(errorMessage(e), 'error');
        return null;
      } finally {
        setBusy(false);
        await refresh();
      }
    },
    [push, refresh],
  );

  const book = useCallback(
    (roomId: string, start: Date, end: Date) =>
      run(() => api.createBooking(roomId, start, end), () => `Booked. Check in within ${NO_SHOW_MIN} minutes.`),
    [run],
  );
  const extend = useCallback(
    (id: number) => run(() => api.extendBooking(id), (b) => `Extended until ${hhmm(b.end)}.`),
    [run],
  );
  const leave = useCallback(
    (id: number) => run(() => api.endBooking(id), () => 'Thanks! We will check the room in a minute.'),
    [run],
  );
  const cancel = useCallback((id: number) => run(() => api.cancelBooking(id), () => 'Booking cancelled.'), [run]);

  return { book, extend, leave, cancel, busy };
}
