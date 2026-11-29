import type { Booking } from '../../api/types';
import { useBookingActions } from '../../hooks/useBookingActions';
import { roomName } from '../../utils/rooms';
import { dayLabel, hhmm } from '../../utils/time';
import Button from '../common/Button';
import styles from './UpcomingBookingRow.module.css';

export default function UpcomingBookingRow({ booking }: { booking: Booking }) {
  const { cancel, busy } = useBookingActions();
  return (
    <li className={styles.row}>
      <span className={styles.room}>{roomName(booking.roomId)}</span>
      <span className={styles.when}>
        {dayLabel(booking.start)} · {hhmm(booking.start)}–{hhmm(booking.end)}
      </span>
      <Button size="sm" disabled={busy} onClick={() => cancel(booking.id)} aria-label={`Cancel booking of ${roomName(booking.roomId)}`}>
        Cancel
      </Button>
    </li>
  );
}
