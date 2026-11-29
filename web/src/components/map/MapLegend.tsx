import { useIsMobile } from '../../hooks/useIsMobile';
import { useStoredFlag } from '../../hooks/useStoredFlag';
import { bookableLooks, OPEN_LEVELS } from '../../utils/roomStates';
import Icon from '../common/Icon';
import styles from './MapLegend.module.css';

function Swatch({ fill, dashed = false }: { fill: string; dashed?: boolean }) {
  return <span className={`${styles.swatch} ${dashed ? styles.dashed : ''}`} style={{ background: `var(${fill})` }} />;
}

export default function MapLegend() {
  const mobile = useIsMobile();
  // Open by default on big screens, folded on phones where it would cover the map.
  const [open, setOpen] = useStoredFlag(mobile ? 'cra.legendOpen.mobile' : 'cra.legendOpen', !mobile);

  if (!open) {
    return (
      <button type="button" className={styles.reopen} aria-label="Show legend" onClick={() => setOpen(true)}>
        <Icon name="help" />
      </button>
    );
  }

  return (
    <aside className={styles.legend} aria-label="Legend">
      <button type="button" className={styles.close} aria-label="Hide legend" onClick={() => setOpen(false)}>
        <Icon name="close" size={16} />
      </button>
      <p className={styles.title}>Bookable rooms</p>
      <ul className={styles.list}>
        {bookableLooks().map((l) => (
          <li key={l.word}>
            <Swatch fill={l.fill} dashed={l.dashed} /> {l.word}
          </li>
        ))}
      </ul>
      <p className={styles.title}>Open rooms</p>
      <ul className={styles.list}>
        {OPEN_LEVELS.map((l) => (
          <li key={l.word}>
            <Swatch fill={l.fill} /> {l.word}
          </li>
        ))}
      </ul>
      <ul className={`${styles.list} ${styles.extra}`}>
        <li>
          <Swatch fill="--service" /> No sensor
        </li>
        <li>
          <Icon name="calendar" size={18} /> Can be booked
        </li>
        <li>
          <span className={styles.live} /> Live device
        </li>
      </ul>
    </aside>
  );
}
