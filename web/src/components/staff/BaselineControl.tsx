import { useBaseline } from '../../hooks/useBaseline';
import { relativeDayTime } from '../../utils/time';
import Button from '../common/Button';
import Skeleton from '../common/Skeleton';
import styles from './BaselineControl.module.css';

/** Staff block in the room panel: when the clean baseline was taken, and a button to take it again. */
export default function BaselineControl({ roomId }: { roomId: string }) {
  const { baselineAt, loaded, taking, start } = useBaseline(roomId);
  return (
    <section className={styles.block} aria-label="Clean baseline">
      <h3 className={styles.heading}>Room check</h3>
      {loaded ? (
        <p className={styles.line}>
          Clean baseline: <b className={baselineAt ? '' : styles.missing}>{baselineAt ? relativeDayTime(baselineAt) : 'missing'}</b>
        </p>
      ) : (
        <Skeleton width="60%" height={22} />
      )}
      <Button variant="primary" block disabled={taking} onClick={start}>
        {taking ? 'Taking photo…' : 'Set clean baseline'}
      </Button>
      <p className={styles.small}>Make sure the room is empty and tidy. The device takes a photo, the room check compares later photos with it.</p>
    </section>
  );
}
