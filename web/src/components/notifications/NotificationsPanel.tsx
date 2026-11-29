import type { RefObject } from 'react';
import type { Notification } from '../../api/types';
import { useBookingActions } from '../../hooks/useBookingActions';
import { isRunning, useMyBookings } from '../../hooks/useMyBookings';
import { useNotifications } from '../../hooks/useNotifications';
import Button from '../common/Button';
import EmptyState from '../common/EmptyState';
import Icon from '../common/Icon';
import NotificationItem from './NotificationItem';
import styles from './NotificationsPanel.module.css';

type Props = { onClose: () => void; panelRef: RefObject<HTMLDivElement> };

/** Drop-down list under the bell (full screen on mobile). */
export default function NotificationsPanel({ onClose, panelRef }: Props) {
  const { notifications, unread, markRead, markAllRead } = useNotifications();
  const { bookings } = useMyBookings();
  const { extend } = useBookingActions();
  const now = new Date();
  const running = new Set(bookings.filter((b) => isRunning(b, now)).map((b) => b.id));

  const onExtend = async (n: Notification) => {
    if (n.bookingId !== null && (await extend(n.bookingId))) await markRead(n.id);
  };

  return (
    <div className={styles.panel} ref={panelRef} role="dialog" aria-label="Notifications">
      <div className={styles.head}>
        <h2 className={styles.title}>Notifications</h2>
        <Button size="sm" variant="ghost" disabled={unread === 0} onClick={() => markAllRead()}>
          Mark all read
        </Button>
        <button type="button" className={styles.close} aria-label="Close notifications" onClick={onClose}>
          <Icon name="close" />
        </button>
      </div>
      {notifications.length === 0 ? (
        <EmptyState text="Nothing new. We will tell you here when something happens." />
      ) : (
        <ul className={styles.list}>
          {notifications.map((n) => (
            <NotificationItem
              key={n.id}
              n={n}
              canExtend={n.bookingId !== null && running.has(n.bookingId)}
              onExtend={onExtend}
              onRead={(x) => markRead(x.id)}
            />
          ))}
        </ul>
      )}
    </div>
  );
}
