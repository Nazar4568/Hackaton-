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

export async function getRoomStates(): Promise<RoomState[]> {
  const res = await fetch(`${API_URL}/api/rooms/state`);
  if (!res.ok) throw new Error(`GET /api/rooms/state: ${res.status}`);
  const body = (await res.json()) as { rooms: RoomState[] };
  return body.rooms;
}
