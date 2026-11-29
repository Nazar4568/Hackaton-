import { useEffect, useMemo, useState } from 'react';
import rooms from '../../shared/rooms.json';
import { api, errorText, type Slot } from './api';
import {
  HORIZON_DAYS,
  MAX_BOOKING_MIN,
  SHORT_SLOT_HINT_MIN,
  SLOT_MIN,
  addMinutes,
  dateValue,
  daySlots,
  hhmm,
  localDay,
  slotFloor,
} from './time';

const bookable = rooms.rooms.filter((r) => r.type === 'bookable');
const durations = Array.from({ length: MAX_BOOKING_MIN / SLOT_MIN }, (_, i) => (i + 1) * SLOT_MIN);

// A new `changes` value (a summary of my bookings) reloads the taken slots.
type Props = { canBook: boolean; onBooked: () => void; changes: unknown };

export default function BookingForm({ canBook, onBooked, changes }: Props) {
  const today = new Date();
  const [roomId, setRoomId] = useState(bookable[0]?.id ?? '');
  const [day, setDay] = useState(dateValue(today));
  const [start, setStart] = useState('');
  const [duration, setDuration] = useState(60);
  const [taken, setTaken] = useState<Slot[]>([]);
  const [message, setMessage] = useState<string | null>(null);
  const [reload, setReload] = useState(0);

  const dayStart = localDay(day);
  const slots = useMemo(() => daySlots(localDay(day), new Date()), [day, reload]);

  useEffect(() => {
    if (!roomId) return;
    const from = localDay(day);
    api.roomSlots(roomId, from, addMinutes(from, 24 * 60)).then(setTaken, (e) => setMessage(errorText(e)));
  }, [roomId, day, reload, changes]);

  const overlaps = (s: Date, minutes: number) => {
    const e = addMinutes(s, minutes);
    return taken.some((t) => new Date(t.start) < e && new Date(t.end) > s);
  };

  // Keep the chosen start valid when room, day or duration change.
  useEffect(() => {
    const free = slots.filter((s) => !overlaps(s, duration));
    if (!free.some((s) => s.toISOString() === start)) setStart(free[0]?.toISOString() ?? '');
  }, [slots, taken, duration]);

  // A booking that ends with the running slot can be almost over already. Offer to take the next slot too.
  const now = new Date();
  const startDate = start ? new Date(start) : null;
  const slotEnd = addMinutes(slotFloor(now), SLOT_MIN);
  const minutesLeft = Math.ceil((slotEnd.getTime() - now.getTime()) / 60_000);
  const longerEnd = addMinutes(slotEnd, SLOT_MIN);
  const suggestLonger =
    startDate !== null &&
    startDate <= now &&
    addMinutes(startDate, duration).getTime() === slotEnd.getTime() &&
    minutesLeft < SHORT_SLOT_HINT_MIN &&
    (longerEnd.getTime() - startDate.getTime()) / 60_000 <= MAX_BOOKING_MIN &&
    !overlaps(startDate, (longerEnd.getTime() - startDate.getTime()) / 60_000);

  const submit = (e: React.FormEvent) => {
    e.preventDefault();
    if (start) book(new Date(start), addMinutes(new Date(start), duration));
  };

  const book = async (s: Date, end: Date) => {
    try {
      const b = await api.createBooking(roomId, s, end);
      setMessage(`Booked ${roomId} ${hhmm(b.start)}-${hhmm(b.end)} (#${b.id})`);
      onBooked();
    } catch (err) {
      setMessage(errorText(err));
    }
    setReload((n) => n + 1);
  };

  return (
    <section>
      <h2>Book a room</h2>
      <form onSubmit={submit}>
        <label>
          Room{' '}
          <select value={roomId} onChange={(e) => setRoomId(e.target.value)}>
            {bookable.map((r) => (
              <option key={r.id} value={r.id}>
                {r.name} ({r.capacity} seats)
              </option>
            ))}
          </select>
        </label>{' '}
        <label>
          Day{' '}
          <input
            type="date"
            value={day}
            min={dateValue(today)}
            max={dateValue(addMinutes(today, HORIZON_DAYS * 24 * 60))}
            onChange={(e) => e.target.value && setDay(e.target.value)}
          />
        </label>{' '}
        <label>
          Start{' '}
          <select value={start} onChange={(e) => setStart(e.target.value)}>
            {slots.map((s) => (
              <option key={s.toISOString()} value={s.toISOString()} disabled={overlaps(s, duration)}>
                {hhmm(s)}
                {overlaps(s, duration) ? ' (taken)' : ''}
              </option>
            ))}
          </select>
        </label>{' '}
        <label>
          Duration{' '}
          <select value={duration} onChange={(e) => setDuration(Number(e.target.value))}>
            {durations.map((d) => (
              <option key={d} value={d}>
                {d} min
              </option>
            ))}
          </select>
        </label>{' '}
        <button type="submit" disabled={!canBook || !start}>
          Book
        </button>
        {!canBook && <span> Pick a user first.</span>}
      </form>
      {suggestLonger && startDate && (
        <p>
          Only {minutesLeft} min left in this slot.{' '}
          <button type="button" disabled={!canBook} onClick={() => book(startDate, longerEnd)}>
            Book until {hhmm(longerEnd)}?
          </button>
        </p>
      )}
      <p>
        Taken on {dayStart.toLocaleDateString()}:{' '}
        {taken.length === 0
          ? 'nothing'
          : taken.map((t) => `${hhmm(t.start)}-${hhmm(t.end)}${t.mine ? ' (mine)' : ''}`).join(', ')}
      </p>
      {message && <p>{message}</p>}
    </section>
  );
}
