// Shared data for the whole app: the demo user and one 5 s poll of rooms, my bookings and
// notifications. Components read it through hooks and never fetch these themselves.
import { createContext, useCallback, useEffect, useMemo, useRef, useState, type ReactNode } from 'react';
import { NetworkError, setApiUser } from '../api/client';
import { api } from '../api/endpoints';
import type { Booking, Notification, RoomState, User } from '../api/types';
import { DEFAULT_USER_ID, DEMO_USER_ORDER, POLL_MS } from '../config/constants';
import { usePolling } from '../hooks/usePolling';

export type AppData = {
  users: User[];
  userId: string;
  setUserId: (id: string) => void;
  demoMode: boolean;
  rooms: Record<string, RoomState>;
  bookings: Booking[];
  notifications: Notification[];
  /** True once the first poll for the current user came back. */
  loaded: boolean;
  connectionLost: boolean;
  /** Reload rooms, bookings and notifications now, for example after an action. */
  refresh: () => Promise<void>;
  refreshUsers: () => void;
};

export const AppDataContext = createContext<AppData | null>(null);

const STORAGE_KEY = 'cra.userId';

function readStoredUser(): string {
  const fromUrl = new URLSearchParams(location.search).get('user');
  if (fromUrl) return fromUrl;
  try {
    return localStorage.getItem(STORAGE_KEY) ?? DEFAULT_USER_ID;
  } catch {
    return DEFAULT_USER_ID;
  }
}

const initialUser = readStoredUser();
setApiUser(initialUser);

export function AppDataProvider({ children }: { children: ReactNode }) {
  const [userId, setUserIdState] = useState(initialUser);
  const [users, setUsers] = useState<User[]>([]);
  const [demoMode, setDemoMode] = useState(false);
  const [rooms, setRooms] = useState<Record<string, RoomState>>({});
  const [bookings, setBookings] = useState<Booking[]>([]);
  const [notifications, setNotifications] = useState<Notification[]>([]);
  const [loaded, setLoaded] = useState(false);
  const [connectionLost, setConnectionLost] = useState(false);
  const userRef = useRef(userId);

  const refresh = useCallback(async () => {
    const who = userRef.current;
    try {
      const [roomList, mine, notes] = await Promise.all([api.roomStates(), api.myBookings(), api.notifications()]);
      if (userRef.current !== who) return; // the user was switched while loading
      setRooms(Object.fromEntries(roomList.map((r) => [r.id, r])));
      setBookings(mine);
      setNotifications(notes);
      setLoaded(true);
      setConnectionLost(false);
    } catch (e) {
      if (e instanceof NetworkError) setConnectionLost(true);
    }
  }, []);

  const refreshUsers = useCallback(() => {
    api.users().then(
      (list) => setUsers([...list].sort((a, b) => DEMO_USER_ORDER.indexOf(a.id) - DEMO_USER_ORDER.indexOf(b.id))),
      () => {},
    );
  }, []);

  const setUserId = useCallback((id: string) => {
    try {
      localStorage.setItem(STORAGE_KEY, id);
    } catch {
      // private mode, the choice just is not remembered
    }
    setApiUser(id);
    userRef.current = id;
    setUserIdState(id);
    setLoaded(false);
    setBookings([]);
    setNotifications([]);
  }, []);

  usePolling(refresh, POLL_MS, [userId]);

  useEffect(() => {
    api.health().then((h) => setDemoMode(h.demoMode), () => {});
  }, []);

  // Scores change only when a booking gets its outcome, so users are reloaded then.
  const outcomesKey = bookings.map((b) => `${b.id}:${b.outcome}`).join(',');
  useEffect(refreshUsers, [refreshUsers, outcomesKey]);

  const value = useMemo<AppData>(
    () => ({
      users,
      userId,
      setUserId,
      demoMode,
      rooms,
      bookings,
      notifications,
      loaded,
      connectionLost,
      refresh,
      refreshUsers,
    }),
    [users, userId, setUserId, demoMode, rooms, bookings, notifications, loaded, connectionLost, refresh, refreshUsers],
  );

  return <AppDataContext.Provider value={value}>{children}</AppDataContext.Provider>;
}
