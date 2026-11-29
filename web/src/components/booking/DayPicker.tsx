import { HORIZON_DAYS } from '../../config/constants';
import { addDays, dateValue, fromDateValue, sameDay, startOfDay } from '../../utils/time';
import styles from './DayPicker.module.css';

type Props = { day: Date; now: Date; onChange: (day: Date) => void };

export default function DayPicker({ day, now, onChange }: Props) {
  const today = startOfDay(now);
  const tomorrow = addDays(today, 1);
  const other = !sameDay(day, today) && !sameDay(day, tomorrow);

  return (
    <div className={styles.days} role="group" aria-label="Day">
      <button type="button" className={`${styles.chip} ${sameDay(day, today) ? styles.on : ''}`} aria-pressed={sameDay(day, today)} onClick={() => onChange(today)}>
        Today
      </button>
      <button type="button" className={`${styles.chip} ${sameDay(day, tomorrow) ? styles.on : ''}`} aria-pressed={sameDay(day, tomorrow)} onClick={() => onChange(tomorrow)}>
        Tomorrow
      </button>
      <input
        type="date"
        aria-label="Other day"
        className={`${styles.chip} ${styles.date} ${other ? styles.on : ''}`}
        value={dateValue(day)}
        min={dateValue(today)}
        max={dateValue(addDays(today, HORIZON_DAYS))}
        onChange={(e) => e.target.value && onChange(fromDateValue(e.target.value))}
      />
    </div>
  );
}
