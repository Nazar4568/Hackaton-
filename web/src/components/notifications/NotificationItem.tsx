import type { Notification } from '../../api/types';
import { notificationDelta, notificationText, notificationTitle } from '../../utils/notifications';
import { relativeDayTime } from '../../utils/time';
import Button from '../common/Button';
import NotificationImage from './NotificationImage';
import styles from './NotificationItem.module.css';

type Props = {
  n: Notification;
  canExtend: boolean;
  onExtend: (n: Notification) => void;
  onRead: (n: Notification) => void;
};

export default function NotificationItem({ n, canExtend, onExtend, onRead }: Props) {
  const delta = notificationDelta(n);
  const staffMess = n.type === 'mess' && n.audience === 'staff';
  const mess = (n.data.mess as string[] | undefined) ?? [];

  return (
    <li className={`${styles.item} ${n.read ? '' : styles.unread}`} onClick={() => !n.read && onRead(n)}>
      {!n.read && <span className={styles.dot} aria-label="Unread" />}
      <div className={styles.body}>
        <p className={styles.title}>{notificationTitle(n)}</p>
        <p>{notificationText(n)}</p>
        {delta !== null && <p className={styles.delta}>Reliability score {delta}</p>}
        {staffMess && (
          <p className={styles.meta}>
            Mess score {String(n.data.messScore ?? '–')}
            {mess.length > 0 && ` · ${mess.join(', ')}`}
          </p>
        )}
        {n.imageUrl && <NotificationImage path={n.imageUrl} alt={notificationText(n)} wide={staffMess} />}
        {n.type === 'extend_offer' && canExtend && !n.read && (
          <Button
            size="sm"
            variant="primary"
            onClick={(e) => {
              e.stopPropagation();
              onExtend(n);
            }}
          >
            Extend +30 min
          </Button>
        )}
        <p className={styles.time}>{relativeDayTime(n.createdAt)}</p>
      </div>
    </li>
  );
}
