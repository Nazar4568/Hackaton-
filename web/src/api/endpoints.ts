// One function per backend endpoint used by the web app.
import { request } from './client';
import type { AssistantAnswer, Booking, Notification, RoomDetails, RoomState, Slot, User } from './types';

export const api = {
  health: () => request<{ ok: boolean; demoMode: boolean }>('GET', '/api/health'),
  users: () => request<{ users: User[] }>('GET', '/api/users').then((r) => r.users),

  roomStates: () => request<{ rooms: RoomState[] }>('GET', '/api/rooms/state').then((r) => r.rooms),
  roomDetails: (roomId: string) => request<RoomDetails>('GET', `/api/rooms/${roomId}`),
  roomSlots: (roomId: string, from: Date, to: Date) =>
    request<{ slots: Slot[] }>(
      'GET',
      `/api/rooms/${roomId}/bookings?from=${from.toISOString()}&to=${to.toISOString()}`,
    ).then((r) => r.slots),
  setBaseline: (roomId: string) => request<{ requestId: string }>('POST', `/api/rooms/${roomId}/baseline`),

  myBookings: () => request<{ bookings: Booking[] }>('GET', '/api/bookings?mine=true').then((r) => r.bookings),
  pastBookings: () => request<{ bookings: Booking[] }>('GET', '/api/bookings?mine=true&past=true').then((r) => r.bookings),
  createBooking: (roomId: string, start: Date, end: Date) =>
    request<Booking>('POST', '/api/bookings', { roomId, start: start.toISOString(), end: end.toISOString() }),
  cancelBooking: (id: number) => request<Booking>('DELETE', `/api/bookings/${id}`),
  endBooking: (id: number) => request<Booking>('POST', `/api/bookings/${id}/end`),
  extendBooking: (id: number) => request<Booking>('POST', `/api/bookings/${id}/extend`),

  notifications: () =>
    request<{ notifications: Notification[] }>('GET', '/api/notifications').then((r) => r.notifications),
  markRead: (id: number) => request<Notification>('POST', `/api/notifications/${id}/read`),

  demoReset: () => request<{ ok: boolean }>('POST', '/api/demo/reset'),

  assistant: (query: string) => request<AssistantAnswer>('POST', '/api/assistant', { query }),
};
