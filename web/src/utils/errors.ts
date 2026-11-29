// Error codes from the API turned into text for people. Never show raw codes or JSON.
import { ApiError, NetworkError } from '../api/client';

const MESSAGES: Record<string, string> = {
  slot_taken: 'Someone just booked this slot. Pick another time.',
  bad_slot: 'This time is not available.',
  bad_range: 'This date range is not available.',
  bad_request: 'Something in the request was not right. Please try again.',
  not_yours: 'This booking belongs to someone else.',
  not_active: 'This booking is not running anymore.',
  already_started: "This booking has already started, use I'm leaving instead.",
  not_found: 'This item does not exist anymore.',
  no_room: 'This room does not exist.',
  no_user: 'Pick a user first.',
  unknown_user: 'This user is not known.',
  staff_only: 'Only facility staff can do this.',
  offline: 'The room device is offline. Try again when it is back.',
  demo_only: 'Demo reset is only available in demo mode.',
  no_image: 'The picture is not available.',
  assistant_unavailable: 'The assistant is not available right now. Use the map to find a room.',
  assistant_timeout: 'The assistant took too long. Try a shorter question.',
  assistant_bad_answer: 'Sorry, try to ask in other words.',
};

export function errorMessage(e: unknown): string {
  if (e instanceof NetworkError) return 'Connection lost. Please try again in a moment.';
  if (e instanceof ApiError) return MESSAGES[e.code] ?? 'Something went wrong. Please try again.';
  return 'Something went wrong. Please try again.';
}
