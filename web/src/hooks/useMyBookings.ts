import type { Booking } from '../api/types';
import { useAppData } from './useAppData';

/** Between start and end and not finished. Same rule as the backend. */
export function isRunning(b: Booking, now: Date): boolean {
  return (b.state === 'active' || b.state === 'scheduled') && new Date(b.start) <= now && now < new Date(b.end);
}

export function isUpcoming(b: Booking, now: Date): boolean {
  return b.state === 'scheduled' && new Date(b.start) > now;
}

export function useMyBookings() {
  const { bookings, loaded } = useAppData();
  return { bookings, loaded };
}
