import { useActiveBooking } from '../../hooks/useActiveBooking';
import { useBookingActions } from '../../hooks/useBookingActions';
import { useNow } from '../../hooks/useNow';
import { durationText, minutesBetween } from '../../utils/time';
import Button from '../common/Button';
import styles from './ActiveBookingStrip.module.css';

/** Thin strip under the header while I have a running booking or its room check is going on. */
export default function ActiveBookingStrip() {
  const now = useNow(5000);
  const strip = useActiveBooking(now);
  const { extend, leave, busy } = useBookingActions();

  if (strip.kind === 'none') return null;

  return (
    <div className={`${styles.strip} ${styles[strip.kind]}`} role="status" data-strip>
      {strip.kind === 'running' && (
        <>
          <span className={styles.text}>
            <b>{strip.roomName}</b> · ends in {durationText(minutesBetween(now, new Date(strip.booking.end)))}
          </span>
          <span className={styles.actions}>
            <Button size="sm" disabled={busy} onClick={() => extend(strip.booking.id)}>
              Extend +30
            </Button>
            <Button size="sm" variant="primary" disabled={busy} onClick={() => leave(strip.booking.id)}>
              I'm leaving
            </Button>
          </span>
        </>
      )}
      {strip.kind === 'checking' && (
        <span className={styles.text}>
          <b>{strip.roomName}</b> · checking the room…
        </span>
      )}
      {strip.kind === 'result' && (
        <span className={styles.text}>
          <b>{strip.roomName}</b> · {strip.text}
        </span>
      )}
    </div>
  );
}
