import { SCORE_MAX } from '../../config/constants';
import styles from './ScoreRing.module.css';

function colour(score: number): string {
  if (score >= 80) return 'var(--score-good)';
  if (score >= 50) return 'var(--score-mid)';
  return 'var(--score-low)';
}

/** Reliability score 0-100 as a ring. */
export default function ScoreRing({ score }: { score: number }) {
  const r = 70;
  const length = 2 * Math.PI * r;
  const filled = (Math.max(0, Math.min(SCORE_MAX, score)) / SCORE_MAX) * length;
  return (
    <div className={styles.wrap} role="img" aria-label={`Reliability score ${score} of ${SCORE_MAX}`}>
      <svg viewBox="0 0 180 180" width="180" height="180" aria-hidden="true">
        <circle cx="90" cy="90" r={r} className={styles.track} />
        <circle
          cx="90"
          cy="90"
          r={r}
          className={styles.value}
          style={{ stroke: colour(score) }}
          strokeDasharray={`${filled} ${length}`}
          transform="rotate(-90 90 90)"
        />
      </svg>
      <div className={styles.label}>
        <span className={styles.score}>{score}</span>
        <span className={styles.of}>of {SCORE_MAX}</span>
      </div>
    </div>
  );
}
