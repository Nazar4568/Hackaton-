import { useEffect, useState } from 'react';
import { api } from '../api/endpoints';
import type { Booking } from '../api/types';
import { useAppData } from './useAppData';

/** Finished bookings for the profile. Reloaded when one of my current bookings gets its outcome. */
export function usePastBookings() {
  const { bookings, userId } = useAppData();
  const [past, setPast] = useState<Booking[]>([]);
  const [loaded, setLoaded] = useState(false);
  const key = bookings.map((b) => `${b.id}:${b.state}:${b.outcome}:${b.scoreDelta}`).join(',');

  useEffect(() => {
    let alive = true;
    api.pastBookings().then(
      (list) => {
        if (alive) {
          setPast(list);
          setLoaded(true);
        }
      },
      () => alive && setLoaded(true),
    );
    return () => {
      alive = false;
    };
  }, [userId, key]);

  return { past, loaded };
}
