// Floor plans from shared/floorplan.json, imported into the bundle.
import data from '../../../shared/floorplan.json';

export type Point = [number, number];

export type RoomShapeData = { roomId: string; polygon: Point[]; label: Point; live?: boolean };
export type ServiceShapeData = { name: string; kind?: 'corridor'; polygon: Point[]; label: Point };
export type ShapeData = RoomShapeData | ServiceShapeData;

export type FloorPlan = { viewBox: [number, number, number, number]; shapes: ShapeData[] };

const plans = data.floors as unknown as Record<string, FloorPlan>;

export function floorPlan(floorId: string): FloorPlan | undefined {
  return plans[floorId];
}

export function isRoomShape(s: ShapeData): s is RoomShapeData {
  return 'roomId' in s;
}

export function pointsAttr(polygon: Point[]): string {
  return polygon.map(([x, y]) => `${x},${y}`).join(' ');
}

export function bbox(polygon: Point[]) {
  const xs = polygon.map((p) => p[0]);
  const ys = polygon.map((p) => p[1]);
  return { minX: Math.min(...xs), minY: Math.min(...ys), maxX: Math.max(...xs), maxY: Math.max(...ys) };
}

/** Room ids drawn with a live marker (served by a real board). */
export const LIVE_ROOMS: Set<string> = new Set(
  Object.values(plans).flatMap((p) => p.shapes.filter(isRoomShape).filter((s) => s.live).map((s) => s.roomId)),
);
