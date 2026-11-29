import type { FloorInfo } from '../../utils/rooms';
import styles from './FloorSwitcher.module.css';

type Props = { floors: FloorInfo[]; active: string; onChange: (floorId: string) => void };

export default function FloorSwitcher({ floors, active, onChange }: Props) {
  return (
    <div className={styles.switcher} role="group" aria-label="Floor">
      <span className={styles.caption}>Floor</span>
      {floors.map((f) => (
        <button
          key={f.id}
          type="button"
          className={`${styles.floor} ${f.id === active ? styles.active : ''}`}
          aria-pressed={f.id === active}
          aria-label={f.name}
          title={f.name}
          onClick={() => onChange(f.id)}
        >
          {f.order}
        </button>
      ))}
    </div>
  );
}
