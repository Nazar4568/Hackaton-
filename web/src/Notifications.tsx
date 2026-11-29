import { useEffect, useState } from 'react';
import rooms from '../../shared/rooms.json';
import { api, errorText, type Notification } from './api';
import { dayLabel, hhmm } from './time';

const roomName = Object.fromEntries(rooms.rooms.map((r) => [r.id, r.name]));

const TITLES: Record<string, string> = {
  item_left: 'Item left behind',
  released: 'Booking released (no-show)',
  extend_offer: 'Extend your booking?',
  mess: 'Room may need tidying',
  projector_on: 'Projector still on',
  lights_on: 'Lights still on',
  baseline_failed: 'Baseline not set',
  baseline_missing: 'Room check skipped',
};

/** Loads an image that needs X-User-Id once and keeps the blob URL. */
function NotificationImage({ path }: { path: string }) {
  const [src, setSrc] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  useEffect(() => {
    let url: string | null = null;
    api.image(path).then(
      (u) => {
        url = u;
        setSrc(u);
      },
      (e) => setError(errorText(e)),
    );
    return () => {
      if (url) URL.revokeObjectURL(url);
    };
  }, [path]);
  if (error) return <p>{error}</p>;
  return src ? <img src={src} alt="" style={{ maxWidth: 480 }} /> : <p>Loading image...</p>;
}

// `running` holds the ids of my bookings that are running now. Only those can still be extended.
type Props = { items: Notification[]; running: Set<number>; onChanged: () => void };

export default function Notifications({ items, running, onChanged }: Props) {
  const [message, setMessage] = useState<string | null>(null);

  const read = async (n: Notification) => {
    try {
      await api.markRead(n.id);
    } catch (e) {
      setMessage(errorText(e));
    }
    onChanged();
  };

  const extend = async (n: Notification) => {
    if (n.bookingId === null) return;
    try {
      const b = await api.extendBooking(n.bookingId);
      setMessage(`Extended, the booking now ends at ${hhmm(b.end)}`);
      await api.markRead(n.id);
    } catch (e) {
      setMessage(`Extend: ${errorText(e)}`);
    }
    onChanged();
  };

  const unread = items.filter((n) => !n.read).length;

  return (
    <section>
      <h2>Notifications ({unread} unread)</h2>
      {message && <p>{message}</p>}
      {items.length === 0 ? (
        <p>No notifications.</p>
      ) : (
        <ul>
          {items.map((n) => (
            <li key={n.id} data-type={n.type}>
              <p>
                <b>{n.read ? '' : '[new] '}{TITLES[n.type] ?? n.type}</b> ({n.audience}, {roomName[n.roomId] ?? n.roomId},{' '}
                {dayLabel(n.createdAt)} {hhmm(n.createdAt)})
              </p>
              <p>{n.text}</p>
              {n.type === 'mess' && n.audience === 'staff' && (
                <p>
                  Mess score {String(n.data.messScore ?? '-')}, found: {((n.data.mess as string[]) ?? []).join(', ') || 'nothing'},
                  unexplained changes: {String(n.data.unexplained ?? 0)}
                </p>
              )}
              {n.imageUrl && <NotificationImage path={n.imageUrl} />}
              <p>
                {n.type === 'extend_offer' && !n.read && n.bookingId !== null && running.has(n.bookingId) && (
                  <button onClick={() => extend(n)}>Extend +30 min</button>
                )}{' '}
                {!n.read && <button onClick={() => read(n)}>Mark read</button>}
              </p>
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}
