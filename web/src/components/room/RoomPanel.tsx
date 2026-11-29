import { useAssistant } from '../../hooks/useAssistant';
import { useRoomsState } from '../../hooks/useRoomsState';
import { LIVE_ROOMS } from '../../utils/floorplan';
import type { RoomInfo } from '../../utils/rooms';
import AssistantResults from '../assistant/AssistantResults';
import EmptyState from '../common/EmptyState';
import Icon from '../common/Icon';
import BookableRoomDetails from './BookableRoomDetails';
import DeviceOfflineNote from './DeviceOfflineNote';
import OpenRoomDetails from './OpenRoomDetails';
import RoomPanelHeader from './RoomPanelHeader';
import styles from './RoomPanel.module.css';

// onCloseResults: on phones the results cover the map and need their own close button.
type Props = { room: RoomInfo | null; onClose: () => void; onCloseResults?: () => void };

export default function RoomPanel({ room, onClose, onCloseResults }: Props) {
  const { rooms, loaded } = useRoomsState();
  const { hasResults, backToResults } = useAssistant();
  const state = room ? rooms[room.id] : undefined;

  return (
    <aside className={styles.panel} aria-label="Room details">
      {!room && hasResults && (
        <>
          {onCloseResults && (
            <div className={styles.resultsBar}>
              <span>Suggestions</span>
              <button type="button" className={styles.closeResults} aria-label="Close suggestions" onClick={onCloseResults}>
                <Icon name="close" />
              </button>
            </div>
          )}
          <AssistantResults />
        </>
      )}
      {!room && !hasResults && <EmptyState text="Select a room on the map or ask for one." />}
      {room && (
        <div className={styles.content} key={room.id}>
          {hasResults && (
            <button type="button" className={styles.back} onClick={backToResults}>
              ← Back to results
            </button>
          )}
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
