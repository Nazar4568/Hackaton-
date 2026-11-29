import { useState } from 'react';
import rooms from '../../shared/rooms.json';
import { api, errorText, type Booking } from './api';
import { dayLabel, hhmm } from './time';

const roomName = Object.fromEntries(rooms.rooms.map((r) => [r.id, r.name]));

/** Between start and end and not finished. Same rule as the backend. */
export function isRunning(b: Booking, now: Date): boolean {
  return (b.state === 'active' || b.state === 'scheduled') && new Date(b.start) <= now && now < new Date(b.end);
}

type Props = { bookings: Booking[]; now: Date; onChanged: () => void };

export default function MyBookings({ bookings, now, onChanged }: Props) {
  const [message, setMessage] = useState<string | null>(null);

  const act = async (label: string, run: () => Promise<Booking>) => {
    try {
      const b = await run();
      setMessage(`${label}: #${b.id} is now ${b.state}, ends ${hhmm(b.end)}`);
    } catch (e) {
      setMessage(`${label}: ${errorText(e)}`);
    }
    onChanged();
  };

  return (
    <section>
      <h2>My bookings</h2>
      {bookings.length === 0 ? (
        <p>No bookings yet.</p>
      ) : (
        <table>
          <thead>
            <tr>
              <th>#</th>
              <th>Room</th>
              <th>When</th>
              <th>State</th>
              <th>Outcome</th>
              <th></th>
            </tr>
          </thead>
          <tbody>
            {bookings.map((b) => {
              const running = isRunning(b, now);
              const upcoming = b.state === 'scheduled' && new Date(b.start) > now;
              return (
                <tr key={b.id}>
                  <td>{b.id}</td>
                  <td>{roomName[b.roomId] ?? b.roomId}</td>
                  <td>
                    {dayLabel(b.start)} {hhmm(b.start)}-{hhmm(b.end)}
                  </td>
                  <td>{running ? 'active' : b.state}</td>
                  <td>{b.outcome ?? ''}</td>
                  <td>
                    {upcoming && <button onClick={() => act('Cancel', () => api.cancelBooking(b.id))}>Cancel</button>}
                    {running && (
                      <>
                        <button onClick={() => act('Extend', () => api.extendBooking(b.id))}>Extend +30 min</button>{' '}
                        <button onClick={() => act('Leave', () => api.endBooking(b.id))}>I am leaving now</button>
                      </>
                    )}
                  </td>
                </tr>
              );
            })}
          </tbody>
        </table>
      )}
      {message && <p>{message}</p>}
    </section>
  );
}
