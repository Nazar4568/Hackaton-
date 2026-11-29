import { OPEN_LEVELS } from '../../utils/roomStates';
import styles from './OccupancyScale.module.css';

/** quiet / busy / full with the current level marked. */
export default function OccupancyScale({ level }: { level: number }) {
  return (
    <div className={styles.scale} role="img" aria-label={`Occupancy: ${OPEN_LEVELS[level].word}`}>
      {OPEN_LEVELS.map((l, i) => (
        <div key={l.word} className={`${styles.step} ${i === level ? styles.on : ''}`} style={{ background: `var(${l.fill})` }}>
          {l.word}
        </div>
      ))}
    </div>
  );
}
