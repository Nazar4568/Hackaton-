import { useCallback, useEffect, useState } from 'react';
import rooms from '../../shared/rooms.json';
import { api, errorText, setCurrentUser, type Booking, type RoomState } from './api';
import BookingForm from './BookingForm';
import MyBookings from './MyBookings';
import UserSwitch, { initialUserId } from './UserSwitch';

const POLL_MS = 5000;

const startUser = initialUserId();
setCurrentUser(startUser);

export default function App() {
  const [userId, setUserId] = useState<string | null>(startUser);
  const [states, setStates] = useState<Record<string, RoomState>>({});
  const [error, setError] = useState<string | null>(null);
  const [polledAt, setPolledAt] = useState<Date>(new Date());
  const [myBookings, setMyBookings] = useState<Booking[]>([]);

  const changeUser = (id: string | null) => {
    setCurrentUser(id);
    setUserId(id);
  };

  // Room state is polled every 5 s (API.md section 1).
  useEffect(() => {
    let alive = true;
    const poll = async () => {
      try {
        const list = await api.roomStates();
        if (!alive) return;
        setStates(Object.fromEntries(list.map((s) => [s.id, s])));
        setError(null);
      } catch (e) {
        if (alive) setError(errorText(e));
      }
      if (alive) setPolledAt(new Date());
    };
    poll();
    const timer = setInterval(poll, POLL_MS);
    return () => {
      alive = false;
      clearInterval(timer);
    };
  }, []);

  // My bookings are loaded on user change and after every booking action.
  const loadBookings = useCallback(() => {
    if (!userId) {
      setMyBookings([]);
      return;
    }
    api.myBookings().then(setMyBookings, (e) => setError(errorText(e)));
  }, [userId]);
  useEffect(loadBookings, [loadBookings]);

  return (
    <main>
      <header>
        <h1>Smart Campus Room Assistant</h1>
        <UserSwitch userId={userId} onChange={changeUser} />
        <p>{error ? `Error: ${error}` : `Updated ${polledAt.toLocaleTimeString()}`}</p>
      </header>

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
                    </tr>
                  );
                })}
            </tbody>
          </table>
        </section>
      ))}

      <BookingForm key={userId ?? 'nobody'} canBook={userId !== null} onBooked={loadBookings} changes={myBookings} />
      {userId && <MyBookings bookings={myBookings} now={polledAt} onChanged={loadBookings} />}
    </main>
  );
}
