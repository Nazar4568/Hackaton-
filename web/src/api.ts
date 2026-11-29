// Backend REST API, shapes from context/API.md.

export const API_URL: string = (import.meta.env.VITE_API_URL ?? 'http://localhost:8000').replace(/\/$/, '');

export type OpenRoomState = {
  id: string;
  type: 'open';
  online: boolean;
  people: number | null;
  busy: number;
  noise: number | null;
  updatedAt: string | null;
};

export type BookableRoomState = {
  id: string;
  type: 'bookable';
  online: boolean;
  occupied: boolean;
  status: 'free' | 'booked' | 'in_use' | 'checking' | 'offline';
  noise: number | null;
  updatedAt: string | null;
};

export type RoomState = OpenRoomState | BookableRoomState;

export type User = { id: string; name: string; role: 'student' | 'staff'; score: number };

export type Booking = {
  id: number;
  roomId: string;
  userId: string;
  start: string;
  end: string;
  state: 'scheduled' | 'active' | 'completed' | 'no_show' | 'cancelled';
  checkInAt: string | null;
  endedAt: string | null;
  outcome: 'on_time' | 'left_early' | 'overstay' | 'no_show' | null;
};

export type Slot = { start: string; end: string; mine: boolean; bookingId?: number };

export type Notification = {
  id: number;
  audience: 'user' | 'staff';
  type: string;
  roomId: string;
  bookingId: number | null;
  text: string;
  imageUrl: string | null;
  data: Record<string, unknown>;
  createdAt: string;
  read: boolean;
};

export class ApiError extends Error {
  constructor(
    public status: number,
    public code: string,
    message: string,
  ) {
    super(message);
  }
}

// Demo user for X-User-Id. No login, see API.md section 1.
let currentUserId: string | null = null;
export function setCurrentUser(id: string | null) {
  currentUserId = id;
}

async function request<T>(method: string, path: string, body?: unknown): Promise<T> {
  const headers: Record<string, string> = {};
  if (currentUserId) headers['X-User-Id'] = currentUserId;
  if (body !== undefined) headers['Content-Type'] = 'application/json';
  const res = await fetch(`${API_URL}${path}`, {
    method,
    headers,
    body: body === undefined ? undefined : JSON.stringify(body),
  });
  const data = await res.json().catch(() => null);
  if (!res.ok) {
    const err = data?.error;
    throw new ApiError(res.status, err?.code ?? 'error', err?.message ?? `${method} ${path}: ${res.status}`);
  }
  return data as T;
}

export const api = {
  roomStates: () => request<{ rooms: RoomState[] }>('GET', '/api/rooms/state').then((r) => r.rooms),
  users: () => request<{ users: User[] }>('GET', '/api/users').then((r) => r.users),
  health: () => request<{ ok: boolean; demoMode: boolean }>('GET', '/api/health'),
  demoReset: () => request<{ ok: boolean }>('POST', '/api/demo/reset'),
  myBookings: () => request<{ bookings: Booking[] }>('GET', '/api/bookings?mine=true').then((r) => r.bookings),
  roomSlots: (roomId: string, from: Date, to: Date) =>
    request<{ slots: Slot[] }>(
      'GET',
      `/api/rooms/${roomId}/bookings?from=${from.toISOString()}&to=${to.toISOString()}`,
    ).then((r) => r.slots),
  createBooking: (roomId: string, start: Date, end: Date) =>
    request<Booking>('POST', '/api/bookings', { roomId, start: start.toISOString(), end: end.toISOString() }),
  cancelBooking: (id: number) => request<Booking>('DELETE', `/api/bookings/${id}`),
  endBooking: (id: number) => request<Booking>('POST', `/api/bookings/${id}/end`),
  extendBooking: (id: number) => request<Booking>('POST', `/api/bookings/${id}/extend`),
  notifications: () =>
    request<{ notifications: Notification[] }>('GET', '/api/notifications').then((r) => r.notifications),
  markRead: (id: number) => request<Notification>('POST', `/api/notifications/${id}/read`),
  setBaseline: (roomId: string) => request<{ requestId: string }>('POST', `/api/rooms/${roomId}/baseline`),
  /** Images need X-User-Id, so they are fetched and shown as a blob URL, not by <img src> directly. */
  image: async (path: string): Promise<string> => {
    const res = await fetch(`${API_URL}${path}`, { headers: currentUserId ? { 'X-User-Id': currentUserId } : {} });
    if (!res.ok) throw new ApiError(res.status, 'no_image', `GET ${path}: ${res.status}`);
    return URL.createObjectURL(await res.blob());
  },
};

export function errorText(e: unknown): string {
  if (e instanceof ApiError) return `${e.code}: ${e.message}`;
  return String(e);
}
