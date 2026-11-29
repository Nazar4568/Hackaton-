import { useEffect, useRef } from 'react';
import type { Slot } from '../../api/types';
import { NO_SHOW_MIN, SLOT_MIN } from '../../config/constants';
import { useBookingActions } from '../../hooks/useBookingActions';
import { useBookingPicker } from '../../hooks/useBookingPicker';
import { hhmm } from '../../utils/time';
import Button from '../common/Button';
import Skeleton from '../common/Skeleton';
import DayPicker from './DayPicker';
import DurationPicker from './DurationPicker';
import SlotGrid from './SlotGrid';
import styles from './BookingPicker.module.css';

type Props = {
  roomId: string;
  day: Date;
  onDayChange: (day: Date) => void;
  taken: Slot[];
  loading: boolean;
  now: Date;
  focus: boolean;
  onFocused: () => void;
};

export default function BookingPicker({ roomId, day, onDayChange, taken, loading, now, focus, onFocused }: Props) {
  const p = useBookingPicker(taken, now, day);
  const { book, busy } = useBookingActions();
  const ref = useRef<HTMLElement>(null);

  useEffect(() => {
    if (focus) {
      ref.current?.scrollIntoView({ behavior: 'smooth', block: 'start' });
      onFocused();
    }
  }, [focus, onFocused]);

  const submit = (start: Date, end: Date) => book(roomId, start, end);

  return (
    <section className={styles.block} ref={ref} aria-label="Book this room">
      <h3 className={styles.heading}>Book</h3>
      <DayPicker day={day} now={now} onChange={onDayChange} />
      {loading ? (
        <div className={styles.loading}>
          <Skeleton height={44} />
          <Skeleton height={44} />
        </div>
      ) : (
        <SlotGrid slots={p.slots} start={p.start} end={p.end} onPick={p.setStart} />
      )}
      <div className={styles.row}>
        <span className={styles.label}>Duration, min</span>
        <DurationPicker duration={p.duration} isOk={p.durationOk} onChange={p.setDuration} />
      </div>
      {p.shortSlot && p.start && (
        <p className={styles.hint}>
          Only {p.shortSlot.minutesLeft} min left in this slot.{' '}
          <Button size="sm" variant="secondary" disabled={busy} onClick={() => submit(p.start!, p.shortSlot!.until)}>
            Book until {hhmm(p.shortSlot.until)}?
          </Button>
        </p>
      )}
      <Button variant="primary" block disabled={!p.start || !p.end || busy || loading} onClick={() => p.start && p.end && submit(p.start, p.end)}>
        {p.start && p.end ? `Book ${hhmm(p.start)}-${hhmm(p.end)}` : 'No free slot'}
      </Button>
      <p className={styles.small}>
        Slots are {SLOT_MIN} min. Check in within {NO_SHOW_MIN} min or the booking is released.
      </p>
    </section>
  );
}
