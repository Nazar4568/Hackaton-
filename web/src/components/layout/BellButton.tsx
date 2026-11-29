import Icon from '../common/Icon';
import styles from './BellButton.module.css';

type Props = { unread: number; open: boolean; onClick: () => void };

export default function BellButton({ unread, open, onClick }: Props) {
  const label = unread ? `Notifications, ${unread} unread` : 'Notifications';
  return (
    <button type="button" data-bell className={styles.bell} aria-label={label} aria-expanded={open} onClick={onClick}>
      <Icon name="bell" size={22} />
      {unread > 0 && (
        <span className={styles.badge} aria-hidden="true">
          {unread > 9 ? '9+' : unread}
        </span>
      )}
    </button>
  );
}
