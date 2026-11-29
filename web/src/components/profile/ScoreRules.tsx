import { SCORE_MAX, SCORE_RULES } from '../../config/constants';
import { signed } from '../../utils/format';
import styles from './ScoreRules.module.css';

export default function ScoreRules() {
  return (
    <section className={styles.rules} aria-label="How the score works">
      <h2 className={styles.heading}>How the score works</h2>
      <table className={styles.table}>
        <tbody>
          {SCORE_RULES.map((r) => (
            <tr key={r.outcome}>
              <td>{r.label}</td>
              <td className={r.delta > 0 ? styles.plus : styles.minus}>{signed(r.delta)}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p className={styles.note}>
        Everyone starts with {SCORE_MAX}, the score never goes above {SCORE_MAX}. A room check or a mess note never
        changes it. Only you can see your score.
      </p>
    </section>
  );
}
