import { useCallback, useEffect, useRef, useState } from 'react';
import rooms from '../../shared/rooms.json';
import {
  api,
  errorText,
  setCurrentUser,
  type Booking,
  type Notification,
  type RoomState,
  type User,
} from './api';
import BookingForm from './BookingForm';
import MyBookings, { isRunning } from './MyBookings';
import Notifications from './Notifications';
import UserSwitch, { initialUserId } from './UserSwitch';

const POLL_MS = 5000;

const startUser = initialUserId();
setCurrentUser(startUser);

export default function App() {
  const [userId, setUserId] = useState<string | null>(startUser);
  const [users, setUsers] = useState<User[]>([]);
  const [states, setStates] = useState<Record<string, RoomState>>({});
  const [error, setError] = useState<string | null>(null);
  const [polledAt, setPolledAt] = useState<Date>(new Date());
  const [myBookings, setMyBookings] = useState<Booking[]>([]);
  const [notifications, setNotifications] = useState<Notification[]>([]);
  const [roomMessage, setRoomMessage] = useState<string | null>(null);
  const userRef = useRef(userId);

  const isStaff = users.find((u) => u.id === userId)?.role === 'staff';
  // Changes only when one of my bookings changes, so the form does not reload taken slots on every poll.
  const bookingsKey = myBookings.map((x) => `${x.id}:${x.state}:${x.end}:${x.outcome}`).join(',');
  const [demoMode, setDemoMode] = useState(false);

  useEffect(() => {
    api.health().then((h) => setDemoMode(h.demoMode), () => {});
  }, []);

  // Scores change only when a booking gets its outcome, so users are reloaded on booking changes.
  const loadUsers = useCallback(() => {
    api.users().then(setUsers, () => {});
  }, []);
  useEffect(loadUsers, [loadUsers, bookingsKey]);

  const resetDemo = async () => {
    try {
      await api.demoReset();
      setRoomMessage('Demo reset: no bookings, checks or notifications, scores back to the start.');
    } catch (e) {
      setRoomMessage(`Demo reset: ${errorText(e)}`);
    }
    loadUsers();
    poll();
  };

  const changeUser = (id: string | null) => {
    setCurrentUser(id);
    userRef.current = id;
    setUserId(id);
    setMyBookings([]);
    setNotifications([]);
  };

  // Room state, my bookings and notifications are polled every 5 s (API.md section 1).
  const poll = useCallback(async () => {
    const who = userRef.current;
    try {
      const [list, mine, notes] = await Promise.all([
        api.roomStates(),
        who ? api.myBookings() : Promise.resolve([]),
        who ? api.notifications() : Promise.resolve([]),
      ]);
      if (userRef.current !== who) return; // the user was switched while loading
      setStates(Object.fromEntries(list.map((s) => [s.id, s])));
      setMyBookings(mine);
      setNotifications(notes);
      setError(null);
    } catch (e) {
      setError(errorText(e));
    }
    setPolledAt(new Date());
  }, []);

  useEffect(() => {
    poll();
    const timer = setInterval(poll, POLL_MS);
    return () => clearInterval(timer);
  }, [poll, userId]);

  const setBaseline = async (roomId: string) => {
    try {
      const r = await api.setBaseline(roomId);
      setRoomMessage(`Baseline for ${roomId} requested (${r.requestId}). The photo is taken now.`);
    } catch (e) {
      setRoomMessage(`Baseline for ${roomId}: ${errorText(e)}`);
    }
  };

  return (
    <main>
      <header>
        <h1>Smart Campus Room Assistant</h1>
        <UserSwitch users={users} userId={userId} onChange={changeUser} />
        {demoMode && (
          <>
            {' '}
            <button onClick={resetDemo}>Reset demo</button>
          </>
        )}
        <p>{error ? `Error: ${error}` : `Updated ${polledAt.toLocaleTimeString()}`}</p>
      </header>

      {userId && (
        <Notifications
          items={notifications}
          running={new Set(myBookings.filter((b) => isRunning(b, polledAt)).map((b) => b.id))}
          onChanged={poll}
        />
      )}

      {rooms.floors.map((floor) => (
        <section key={floor.id}>
          <h2>{floor.name}</h2>
          <table>
            <thead>
              <tr>
                <th>Room</th>
                <th>Type</th>
                <th>Online</th>
                <th>Status</th>
                <th>People / occupied</th>
                <th>Noise</th>
                <th>Updated</th>
                {isStaff && <th></th>}
              </tr>
            </thead>
            <tbody>
              {rooms.rooms
                .filter((r) => r.floorId === floor.id)
                .map((r) => {
                  const s = states[r.id];
                  return (
                    <tr key={r.id}>
                      <td>{r.name}</td>
                      <td>{r.type}</td>
                      <td>{s ? (s.online ? 'online' : 'offline') : '-'}</td>
                      <td>{s?.type === 'bookable' ? s.status : '-'}</td>
                      <td>
                        {!s
                          ? '-'
                          : s.type === 'open'
                            ? `${s.people ?? '-'} people (busy ${s.busy})`
                            : s.occupied
                              ? 'occupied'
                              : 'empty'}
                      </td>
                      <td>{s?.noise ?? '-'}</td>
                      <td>{s?.updatedAt ? new Date(s.updatedAt).toLocaleTimeString() : '-'}</td>
                      {isStaff && (
                        <td>
                          {r.type === 'bookable' && (
                            <button onClick={() => setBaseline(r.id)}>Set clean baseline</button>
                          )}
                        </td>
                      )}
                    </tr>
                  );
                })}
            </tbody>
          </table>
        </section>
      ))}
      {roomMessage && <p>{roomMessage}</p>}

      <BookingForm key={userId ?? 'nobody'} canBook={userId !== null} onBooked={poll} changes={bookingsKey} />
      {userId && <MyBookings bookings={myBookings} now={polledAt} onChanged={poll} />}
    </main>
  );
}
