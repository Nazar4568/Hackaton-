import AssistantSearchField from '../components/assistant/AssistantSearchField';
import FloorMap from '../components/map/FloorMap';
import FloorSwitcher from '../components/map/FloorSwitcher';
import MapLegend from '../components/map/MapLegend';
import RoomPanel from '../components/room/RoomPanel';
import { MapProvider } from '../context/MapContext';
import { useMapState } from '../hooks/useMapState';
import { useRoomsState } from '../hooks/useRoomsState';
import { FLOORS } from '../utils/rooms';
import styles from './MapPage.module.css';

function MapView() {
  const { rooms } = useRoomsState();
  const { floorId, setFloor, selected, selectRoom, clearSelection, highlighted } = useMapState();

  return (
    <div className={`${styles.page} ${selected ? styles.withRoom : ''}`}>
      <section className={styles.mapArea} aria-label="Campus map">
        <div className={styles.floorBar}>
          <FloorSwitcher floors={FLOORS} active={floorId} onChange={setFloor} />
          <AssistantSearchField />
        </div>
        <div className={styles.map}>
          <FloorMap floorId={floorId} rooms={rooms} selectedRoomId={selected?.id ?? null} highlighted={highlighted} onSelect={(id) => selectRoom(id)} />
          <MapLegend />
        </div>
      </section>
      <RoomPanel room={selected} onClose={clearSelection} />
    </div>
  );
}

export default function MapPage() {
  return (
    <MapProvider>
      <MapView />
    </MapProvider>
  );
}
