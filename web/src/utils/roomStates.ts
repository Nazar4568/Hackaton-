// How a room state looks: colour token and short label. Colour is never the only signal,
// every room also shows its state as text.
import type { RoomState } from '../api/types';
import type { RoomInfo } from './rooms';

export type RoomLook = {
  /** CSS variable name from tokens.css. */
  fill: string;
  /** Short text on the map, for example FREE or 18 ppl. */
  short: string;
  /** Longer word for legends and panels. */
  word: string;
  pulse: boolean;
  dashed: boolean;
};

const BOOKABLE: Record<string, Omit<RoomLook, 'short'> & { short: string }> = {
  free: { fill: '--state-free', short: 'FREE', word: 'Free', pulse: false, dashed: false },
  booked: { fill: '--state-booked', short: 'BOOKED', word: 'Booked', pulse: false, dashed: false },
  in_use: { fill: '--state-in-use', short: 'IN USE', word: 'In use', pulse: false, dashed: false },
  checking: { fill: '--state-checking', short: 'CHECKING', word: 'Checking', pulse: true, dashed: false },
  offline: { fill: '--state-offline', short: 'OFFLINE', word: 'Offline', pulse: false, dashed: true },
};

const OFFLINE: RoomLook = BOOKABLE.offline;
const LOADING: RoomLook = { fill: '--service', short: '…', word: 'Loading', pulse: false, dashed: false };

/** Open rooms: busy level 0-3 from the API mapped onto three turquoise steps. */
export const OPEN_LEVELS = [
  { fill: '--open-quiet', word: 'Quiet' },
  { fill: '--open-busy', word: 'Busy' },
  { fill: '--open-full', word: 'Full' },
];

export function openLevel(busy: number): number {
  if (busy >= 3) return 2;
  if (busy === 2) return 1;
  return 0;
}

export function roomLook(room: RoomInfo, state: RoomState | undefined): RoomLook {
  if (!state) return LOADING;
  if (state.type === 'bookable') return BOOKABLE[state.status] ?? OFFLINE;
  if (!state.online) return OFFLINE;
  const level = OPEN_LEVELS[openLevel(state.busy)];
  const people = state.people ?? 0;
  return { fill: level.fill, short: `${people} ppl`, word: level.word, pulse: false, dashed: false };
}

export function bookableLooks(): RoomLook[] {
  return ['free', 'booked', 'in_use', 'checking', 'offline'].map((k) => BOOKABLE[k]);
}
