// App-wide constants. Booking rules mirror backend/app/config.py and context/API.md.

/** One poll of room state, my bookings and notifications. */
export const POLL_MS = 5000;

export const SLOT_MIN = 30;
export const MAX_BOOKING_MIN = 240;
export const HORIZON_DAYS = 14;
/** Booking durations offered in the room panel. */
export const DURATIONS_MIN = [30, 60, 90, 120];
/** Check in within this time or the booking is released (backend no_show_after_s, without demo mode). */
export const NO_SHOW_MIN = 15;
/** Less than this left in the running slot: suggest booking the next slot too. */
export const SHORT_SLOT_HINT_MIN = NO_SHOW_MIN;
/** Room check result shown in the active booking strip for this long. */
export const CHECK_RESULT_SHOW_MS = 10_000;
export const TOAST_MS = 5000;
/** Phones: up to this width the app uses the mobile layout. */
export const MOBILE_MAX_PX = 768;

/** Relative noise in dB from the device, not calibrated. Only used to pick a word. */
export const NOISE_QUIET_BELOW = 40;
export const NOISE_LOUD_FROM = 55;

/**
 * Reliability points per booking outcome. Copied from backend/app/config.py (score_*),
 * the API has no endpoint for them yet. Keep both in sync.
 */
export const SCORE_RULES: { outcome: string; label: string; delta: number }[] = [
  { outcome: 'on_time', label: 'On time', delta: 2 },
  { outcome: 'left_early', label: 'Left early', delta: -5 },
  { outcome: 'overstay', label: 'Overstay', delta: -5 },
  { outcome: 'no_show', label: 'No-show', delta: -15 },
];
export const SCORE_MAX = 100;

/** Demo users in the switcher, in this order. */
export const DEMO_USER_ORDER = ['u-anna', 'u-ben', 'u-staff'];
export const DEFAULT_USER_ID = 'u-anna';
