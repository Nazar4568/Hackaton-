import { useEffect, useState } from 'react';
import rooms from '../../shared/rooms.json';
import { getRoomStates, type RoomState } from './api';

const POLL_MS = 5000;

export default function App() {
  const [states, setStates] = useState<Record<string, RoomState>>({});
  const [error, setError] = useState<string | null>(null);
  const [polledAt, setPolledAt] = useState<Date | null>(null);

  useEffect(() => {
    let alive = true;
    const poll = async () => {
      try {
        const list = await getRoomStates();
        if (!alive) return;
        setStates(Object.fromEntries(list.map((s) => [s.id, s])));
        setError(null);
        setPolledAt(new Date());
      } catch (e) {
        if (alive) setError(String(e));
      }
    };
    poll();
    const timer = setInterval(poll, POLL_MS);
    return () => {
      alive = false;
      clearInterval(timer);
    };
  }, []);

  return (
    <main>
      <h1>Smart Campus Room Assistant</h1>
      <p>
        {error ? `Error: ${error}` : polledAt ? `Updated ${polledAt.toLocaleTimeString()}` : 'Loading...'}
      </p>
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
    </main>
  );
}
