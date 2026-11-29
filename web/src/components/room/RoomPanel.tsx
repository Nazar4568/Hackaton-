import type { RoomInfo } from '../../utils/rooms';
import EmptyState from '../common/EmptyState';
import styles from './RoomPanel.module.css';

type Props = { room: RoomInfo | null; onClose: () => void };

export default function RoomPanel({ room }: Props) {
  return (
    <aside className={styles.panel} aria-label="Room details">
      {room ? <h2 className={styles.title}>{room.name}</h2> : <EmptyState text="Select a room to see details" />}
    </aside>
  );
}
