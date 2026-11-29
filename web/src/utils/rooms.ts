// Static rooms and floors from shared/rooms.json (imported into the bundle, API.md section 2).
import data from '../../../shared/rooms.json';

export type RoomInfo = { id: string; name: string; floorId: string; type: 'open' | 'bookable'; capacity: number };
export type FloorInfo = { id: string; name: string; order: number };

export const ROOMS: RoomInfo[] = data.rooms as RoomInfo[];
export const FLOORS: FloorInfo[] = [...data.floors].sort((a, b) => a.order - b.order);

const byId = new Map(ROOMS.map((r) => [r.id, r]));

export function roomInfo(id: string): RoomInfo | undefined {
  return byId.get(id);
}

export function roomName(id: string): string {
  return byId.get(id)?.name ?? id;
}
