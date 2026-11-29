import { useRoomsState } from '../../hooks/useRoomsState';
import { LIVE_ROOMS } from '../../utils/floorplan';
import type { RoomInfo } from '../../utils/rooms';
import EmptyState from '../common/EmptyState';
import BookableRoomDetails from './BookableRoomDetails';
import DeviceOfflineNote from './DeviceOfflineNote';
import OpenRoomDetails from './OpenRoomDetails';
import RoomPanelHeader from './RoomPanelHeader';
import styles from './RoomPanel.module.css';

type Props = { room: RoomInfo | null; onClose: () => void };

export default function RoomPanel({ room, onClose }: Props) {
  const { rooms, loaded } = useRoomsState();
  const state = room ? rooms[room.id] : undefined;

  return (
    <aside className={styles.panel} aria-label="Room details">
      {!room ? (
        <EmptyState text="Select a room to see details" />
      ) : (
        <div className={styles.content} key={room.id}>
          <RoomPanelHeader room={room} live={LIVE_ROOMS.has(room.id)} onClose={onClose} />
          {loaded && state && !state.online && <DeviceOfflineNote />}
          {room.type === 'open' ? (
            <OpenRoomDetails state={state?.type === 'open' ? state : undefined} />
          ) : (
            <BookableRoomDetails room={room} state={state?.type === 'bookable' ? state : undefined} />
          )}
        </div>
      )}
    </aside>
  );
}
