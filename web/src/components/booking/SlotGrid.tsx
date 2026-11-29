import type { SlotOption } from '../../hooks/useBookingPicker';
import { hhmm } from '../../utils/time';
import styles from './SlotGrid.module.css';

type Props = { slots: SlotOption[]; start: Date | null; end: Date | null; onPick: (start: Date) => void };

export default function SlotGrid({ slots, start, end, onPick }: Props) {
  if (slots.length === 0) return <p className={styles.none}>No more slots today.</p>;
  return (
    <div className={styles.grid} role="group" aria-label="Start time">
      {slots.map((s) => {
        const inRange = start !== null && end !== null && s.start >= start && s.start < end;
        const isStart = start?.getTime() === s.start.getTime();
        const cls = [styles.slot, s.taken ? styles.taken : '', inRange ? styles.picked : '', isStart ? styles.first : ''].join(' ');
        return (
          <button
            key={s.start.getTime()}
            type="button"
            className={cls}
            disabled={s.taken}
            aria-pressed={isStart}
            aria-label={`${hhmm(s.start)}${s.taken ? ', taken' : ''}${s.isNow ? ', now' : ''}`}
            onClick={() => onPick(s.start)}
          >
            <span>{hhmm(s.start)}</span>
            {s.isNow && <span className={styles.now}>Now</span>}
          </button>
        );
      })}
    </div>
  );
}
