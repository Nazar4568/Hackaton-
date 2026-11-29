import { DURATIONS_MIN } from '../../config/constants';
import styles from './DurationPicker.module.css';

type Props = { duration: number; isOk: (min: number) => boolean; onChange: (min: number) => void };

export default function DurationPicker({ duration, isOk, onChange }: Props) {
  return (
    <div className={styles.days} role="group" aria-label="Duration in minutes">
      {DURATIONS_MIN.map((d) => (
        <button
          key={d}
          type="button"
          className={`${styles.chip} ${d === duration ? styles.on : ''}`}
          aria-pressed={d === duration}
          disabled={!isOk(d)}
          onClick={() => onChange(d)}
        >
          {d}
        </button>
      ))}
      <span className="visually-hidden">minutes</span>
    </div>
  );
}
