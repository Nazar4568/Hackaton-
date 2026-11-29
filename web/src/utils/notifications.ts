// Titles and texts of notifications for people.
import type { Notification } from '../api/types';
import { roomName } from './rooms';

const TITLES: Record<string, string> = {
  item_left: 'Item left behind',
  released: 'Booking released',
  extend_offer: 'Extend your booking?',
  mess: 'Room may need tidying',
  projector_on: 'Projector still on',
  lights_on: 'Lights still on',
  baseline_failed: 'Clean baseline not set',
  baseline_missing: 'Room check skipped',
};

export function notificationTitle(n: Notification): string {
  return TITLES[n.type] ?? 'Notification';
}

/** The main line. Some types read better when built from data than from the backend text. */
export function notificationText(n: Notification): string {
  if (n.type === 'item_left' && typeof n.data.label === 'string') {
    return `You left a ${n.data.label} in ${roomName(n.roomId)}.`;
  }
  return n.text.replace(/\s*Reliability score -?\d+ for [^.]+\./, '');
}

/** Points taken for the booking, if any. */
export function notificationDelta(n: Notification): number | null {
  return typeof n.data.delta === 'number' ? n.data.delta : null;
}
