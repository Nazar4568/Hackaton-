// Response shapes from context/API.md.

export type BookableStatus = 'free' | 'booked' | 'in_use' | 'checking' | 'offline';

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
  status: BookableStatus;
  noise: number | null;
  updatedAt: string | null;
};

export type RoomState = OpenRoomState | BookableRoomState;

export type RoomDetails = {
  room: { id: string; name: string; floorId: string; type: 'open' | 'bookable'; capacity: number };
  today?: Slot[];
  baselineAt?: string | null;
};

export type User = { id: string; name: string; role: 'student' | 'staff'; score: number };

export type BookingState = 'scheduled' | 'active' | 'completed' | 'no_show' | 'cancelled';
export type Outcome = 'on_time' | 'left_early' | 'overstay' | 'no_show';

export type Booking = {
  id: number;
  roomId: string;
  userId: string;
  start: string;
  end: string;
  state: BookingState;
  checkInAt: string | null;
  endedAt: string | null;
  outcome: Outcome | null;
  /** Room check after the booking. */
  checkStatus: 'pending' | 'running' | 'done' | 'skipped' | 'error' | null;
  /** Reliability points this booking changed, null while it has no outcome. */
  scoreDelta: number | null;
};

export type Slot = { start: string; end: string; mine: boolean; bookingId?: number };

export type AssistantRoom = {
  roomId: string;
  name: string;
  reason: string;
  /** Bookable: free, booked, in_use, checking, offline. Open: quiet, busy, full, offline. */
  status: string;
  /** ISO time when a free bookable room gets booked, null if free for the rest of the day. */
  freeUntil: string | null;
};

export type AssistantAnswer = { answer: string; rooms: AssistantRoom[] };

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
