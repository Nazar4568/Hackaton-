import type { RoomInfo } from '../../utils/rooms';
import Icon from '../common/Icon';
import styles from './RoomPanelHeader.module.css';

type Props = { room: RoomInfo; live: boolean; onClose: () => void };

export default function RoomPanelHeader({ room, live, onClose }: Props) {
  return (
    <header className={styles.header}>
      <div className={styles.top}>
        <h2 className={styles.name}>{room.name}</h2>
        <button type="button" className={styles.close} aria-label="Close room details" onClick={onClose}>
          <Icon name="close" />
        </button>
      </div>
      <p className={styles.meta}>
        <span className={styles.type}>
          {room.type === 'bookable' ? (
            <>
              <Icon name="calendar" size={16} /> Bookable
            </>
          ) : (
            <>
              <Icon name="door" size={16} /> Open room
            </>
          )}
        </span>
        <span>· up to {room.capacity} people</span>
        {live && (
          <span className={styles.live}>
            <span className={styles.dot} aria-hidden="true" /> Live device
          </span>
        )}
      </p>
    </header>
  );
}
