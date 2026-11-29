// What the active booking strip shows: a running booking, its room check, then the result for a while.
import { useEffect, useRef, useState } from 'react';
import type { Booking } from '../api/types';
import { CHECK_RESULT_SHOW_MS } from '../config/constants';
import { roomName } from '../utils/rooms';
import { isRunning } from './useMyBookings';
import { useAppData } from './useAppData';

export type StripState =
  | { kind: 'none' }
  | { kind: 'running'; booking: Booking; roomName: string }
  | { kind: 'checking'; booking: Booking; roomName: string }
  | { kind: 'result'; booking: Booking; roomName: string; text: string };

const CHECKING = ['pending', 'running'];

export function useActiveBooking(now: Date): StripState {
  const { bookings, notifications } = useAppData();
  // Bookings seen while their check was still going, and when their result first showed up.
  const watching = useRef<Set<number>>(new Set());
  const [results, setResults] = useState<Record<number, number>>({});

  useEffect(() => {
    const finished: Record<number, number> = {};
    for (const b of bookings) {
      if (b.checkStatus && CHECKING.includes(b.checkStatus)) watching.current.add(b.id);
      else if (watching.current.has(b.id) && b.checkStatus) {
        watching.current.delete(b.id);
        finished[b.id] = Date.now();
      }
    }
    if (Object.keys(finished).length) setResults((r) => ({ ...r, ...finished }));
  }, [bookings]);

  const running = bookings.find((b) => isRunning(b, now));
  if (running) return { kind: 'running', booking: running, roomName: roomName(running.roomId) };

  const checking = bookings.find((b) => b.checkStatus && CHECKING.includes(b.checkStatus));
  if (checking) return { kind: 'checking', booking: checking, roomName: roomName(checking.roomId) };

  const shown = bookings.find((b) => results[b.id] && Date.now() - results[b.id] < CHECK_RESULT_SHOW_MS);
  if (shown) {
    const item = notifications.find((n) => n.bookingId === shown.id && n.type === 'item_left');
    const label = typeof item?.data.label === 'string' ? item.data.label : 'something';
    const delta = shown.scoreDelta;
    const text = item
      ? `You left a ${label}, see notifications`
      : shown.checkStatus === 'error'
        ? 'The room check could not run, no points lost'
        : `All good${delta ? `, ${delta > 0 ? '+' : ''}${delta}` : ''}`;
    return { kind: 'result', booking: shown, roomName: roomName(shown.roomId), text };
  }
  return { kind: 'none' };
}
