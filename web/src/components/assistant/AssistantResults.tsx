import { useAssistant } from '../../hooks/useAssistant';
import { useMapState } from '../../hooks/useMapState';
import { useRoomsState } from '../../hooks/useRoomsState';
import Button from '../common/Button';
import Skeleton from '../common/Skeleton';
import AssistantResultCard from './AssistantResultCard';
import styles from './AssistantResults.module.css';

/** Room finder answer in the side panel. */
export default function AssistantResults() {
  const { query, status, answer, error } = useAssistant();
  const { selectRoom, setHighlighted } = useMapState();
  const { rooms } = useRoomsState();

  const showFree = () => {
    const free = Object.values(rooms).filter((r) => r.type === 'bookable' && r.status === 'free');
    setHighlighted(new Set(free.map((r) => r.id)));
  };

  return (
    <div className={styles.results}>
      <p className={styles.query}>“{query}”</p>
      {status === 'loading' && (
        <>
          <p className={styles.answer} role="status">
            Looking for rooms…
          </p>
          {[0, 1, 2].map((i) => (
            <div key={i} className={styles.card}>
              <Skeleton width="50%" height={20} />
              <Skeleton width="90%" />
              <Skeleton width="40%" />
            </div>
          ))}
        </>
      )}
      {status === 'error' && <p className={styles.error}>{error}</p>}
      {status === 'done' && answer && (
        <>
          <p className={styles.answer}>{answer.answer}</p>
          {answer.rooms.map((r) => (
            <AssistantResultCard
              key={r.roomId}
              room={r}
              onShow={() => selectRoom(r.roomId)}
              onBook={() => selectRoom(r.roomId, { focusBooking: true })}
            />
          ))}
          {answer.rooms.length === 0 && (
            <Button className={styles.freeChip} onClick={showFree}>
              Show all free rooms
            </Button>
          )}
        </>
      )}
    </div>
  );
}
