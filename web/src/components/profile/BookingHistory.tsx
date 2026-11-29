import type { Booking } from '../../api/types';
import { signed } from '../../utils/format';
import { roomName } from '../../utils/rooms';
import { dayLabel, hhmm } from '../../utils/time';
import EmptyState from '../common/EmptyState';
import OutcomeBadge from './OutcomeBadge';
import styles from './BookingHistory.module.css';

export default function BookingHistory({ bookings }: { bookings: Booking[] }) {
  return (
    <section className={styles.history} aria-label="Booking history">
      <h2 className={styles.heading}>History</h2>
      {bookings.length === 0 ? (
        <EmptyState text="No finished bookings yet." />
      ) : (
        <ul className={styles.list}>
          {bookings.map((b) => (
            <li key={b.id} className={styles.row}>
              <span className={styles.room}>{roomName(b.roomId)}</span>
              <span className={styles.when}>
                {dayLabel(b.start)} · {hhmm(b.start)}–{hhmm(b.end)}
              </span>
              <OutcomeBadge booking={b} />
              <span className={`${styles.delta} ${(b.scoreDelta ?? 0) < 0 ? styles.minus : ''}`}>
                {b.scoreDelta !== null ? signed(b.scoreDelta) : '–'}
              </span>
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}
