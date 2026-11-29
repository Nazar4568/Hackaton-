import { useCallback, useEffect, useState } from 'react';
import { api } from '../api/endpoints';
import type { Slot } from '../api/types';
import { addDays, startOfDay } from '../utils/time';

/**
 * Taken slots of one room for one local day. Reloaded when `refreshKey` changes,
 * for example when the room state or my bookings change.
 */
export function useRoomSlots(roomId: string | null, day: Date, refreshKey: string) {
  const [slots, setSlots] = useState<Slot[]>([]);
  const [loading, setLoading] = useState(true);
  const [tick, setTick] = useState(0);
  const dayKey = startOfDay(day).getTime();

  useEffect(() => {
    if (!roomId) return;
    let alive = true;
    const from = new Date(dayKey);
    api.roomSlots(roomId, from, addDays(from, 1)).then(
      (s) => {
        if (alive) {
          setSlots(s);
          setLoading(false);
        }
      },
      () => alive && setLoading(false),
    );
    return () => {
      alive = false;
    };
  }, [roomId, dayKey, refreshKey, tick]);

  // A new room or day starts with a skeleton instead of the old room's slots.
  useEffect(() => {
    setLoading(true);
    setSlots([]);
  }, [roomId, dayKey]);

  const reload = useCallback(() => setTick((n) => n + 1), []);
  return { slots, loading, reload };
}
