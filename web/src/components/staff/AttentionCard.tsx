import type { Notification } from '../../api/types';
import { useBaseline } from '../../hooks/useBaseline';
import { roomName } from '../../utils/rooms';
import { notificationText, notificationTitle } from '../../utils/notifications';
import { relativeDayTime } from '../../utils/time';
import Button from '../common/Button';
import NotificationImage from '../notifications/NotificationImage';
import styles from './AttentionCard.module.css';

type Props = { n: Notification; onDone: (n: Notification) => void };

/** A room that needs staff: mess with the annotated photo, or a baseline problem. */
export default function AttentionCard({ n, onDone }: Props) {
  const baseline = useBaseline(n.roomId);
  const mess = (n.data.mess as string[] | undefined) ?? [];
  const isMess = n.type === 'mess';

  return (
    <article className={styles.card}>
      <div className={styles.head}>
        <h2 className={styles.room}>{roomName(n.roomId)}</h2>
        <span className={`${styles.tag} ${isMess ? styles.mess : styles.baseline}`}>{notificationTitle(n)}</span>
        <span className={styles.time}>{relativeDayTime(n.createdAt)}</span>
      </div>
      <p>{notificationText(n)}</p>
      {isMess && (
        <p className={styles.meta}>
          Mess score <b>{String(n.data.messScore ?? '–')}</b>
          {mess.length > 0 && <> · found: {mess.join(', ')}</>}
          {Number(n.data.unexplained ?? 0) > 0 && <> · {String(n.data.unexplained)} unexplained change(s)</>}
        </p>
      )}
      {n.imageUrl && <NotificationImage path={n.imageUrl} alt={`After photo of ${roomName(n.roomId)}`} wide />}
      <div className={styles.actions}>
        {n.type === 'baseline_failed' && (
          <Button disabled={baseline.taking} onClick={baseline.start}>
            {baseline.taking ? 'Taking photo…' : 'Try again'}
          </Button>
        )}
        {n.type === 'baseline_missing' && (
          <Button disabled={baseline.taking} onClick={baseline.start}>
            {baseline.taking ? 'Taking photo…' : 'Set clean baseline'}
          </Button>
        )}
        <Button variant="primary" onClick={() => onDone(n)}>
          Done
        </Button>
      </div>
    </article>
  );
}
