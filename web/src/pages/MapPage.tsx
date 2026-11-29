import { useState } from 'react';
import FloorMap from '../components/map/FloorMap';
import FloorSwitcher from '../components/map/FloorSwitcher';
import MapLegend from '../components/map/MapLegend';
import RoomPanel from '../components/room/RoomPanel';
import { useRoomsState } from '../hooks/useRoomsState';
import { useRoute } from '../hooks/useRoute';
import { FLOORS, roomInfo } from '../utils/rooms';
import styles from './MapPage.module.css';

export default function MapPage() {
  const { roomId, navigate } = useRoute();
  const { rooms } = useRoomsState();
  const selected = roomId ? roomInfo(roomId) : undefined;
  const [floorChoice, setFloorChoice] = useState(FLOORS[0]?.id ?? '');
  // The floor of the selected room wins, so a link to a room opens its floor.
  const floorId = selected?.floorId ?? floorChoice;

  const changeFloor = (id: string) => {
    setFloorChoice(id);
    if (selected && selected.floorId !== id) navigate('map');
  };

  return (
    <div className={`${styles.page} ${selected ? styles.withRoom : ''}`}>
      <section className={styles.mapArea} aria-label="Campus map">
        <div className={styles.floorBar}>
          <FloorSwitcher floors={FLOORS} active={floorId} onChange={changeFloor} />
        </div>
        <div className={styles.map}>
          <FloorMap floorId={floorId} rooms={rooms} selectedRoomId={selected?.id ?? null} onSelect={(id) => navigate('map', id)} />
          <MapLegend />
        </div>
      </section>
      <RoomPanel room={selected ?? null} onClose={() => navigate('map')} />
    </div>
  );
}
