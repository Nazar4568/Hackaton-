import type { Booking } from '../../api/types';
import { NO_SHOW_MIN } from '../../config/constants';
import { useBookingActions } from '../../hooks/useBookingActions';
import { roomName } from '../../utils/rooms';
import { addMinutes, durationText, hhmm, minutesBetween } from '../../utils/time';
import Button from '../common/Button';
import styles from './ActiveBookingCard.module.css';

type Props = { booking: Booking; now: Date };

export default function ActiveBookingCard({ booking, now }: Props) {
  const { extend, leave, busy } = useBookingActions();
  const end = new Date(booking.end);
  const checkInBy = addMinutes(new Date(booking.start), NO_SHOW_MIN);

  return (
    <article className={styles.card} aria-label="Active booking">
      <div className={styles.head}>
        <span className={styles.badge}>Now</span>
        <h2 className={styles.room}>{roomName(booking.roomId)}</h2>
      </div>
      <p className={styles.time}>
        {hhmm(booking.start)}–{hhmm(booking.end)} · ends in {durationText(minutesBetween(now, end))}
      </p>
      <p className={booking.checkInAt ? styles.in : styles.waiting}>
        {booking.checkInAt ? 'We see you in the room ✓' : `Waiting for you, check in by ${hhmm(checkInBy)}`}
      </p>
      <div className={styles.actions}>
        <Button disabled={busy} onClick={() => extend(booking.id)}>
          Extend +30
        </Button>
        <Button variant="primary" disabled={busy} onClick={() => leave(booking.id)}>
          I'm leaving
        </Button>
      </div>
    </article>
  );
}
