import { useEffect, useState } from 'react';
import AssistantAskButton from '../components/assistant/AssistantAskButton';
import AssistantSearchField from '../components/assistant/AssistantSearchField';
import FloorMap from '../components/map/FloorMap';
import FloorSwitcher from '../components/map/FloorSwitcher';
import MapLegend from '../components/map/MapLegend';
import RoomPanel from '../components/room/RoomPanel';
import { MapProvider } from '../context/MapContext';
import { useIsMobile } from '../hooks/useIsMobile';
import { useMapState } from '../hooks/useMapState';
import { useRoomsState } from '../hooks/useRoomsState';
import { FLOORS } from '../utils/rooms';
import styles from './MapPage.module.css';

function MapView() {
  const { rooms } = useRoomsState();
  const { floorId, setFloor, selected, selectRoom, clearSelection, highlighted, hasResults, assistant } = useMapState();
  const mobile = useIsMobile();
  // On phones the panel covers the map, so it opens only for a room or fresh results.
  const [resultsHidden, setResultsHidden] = useState(false);
  useEffect(() => {
    if (assistant.status === 'loading') setResultsHidden(false);
  }, [assistant.status]);
  const showPanel = !mobile || selected !== null || (hasResults && !resultsHidden);

  return (
    <div className={`${styles.page} ${selected ? styles.withRoom : ''}`}>
      <section className={styles.mapArea} aria-label="Campus map">
        <div className={styles.floorBar}>
          <FloorSwitcher floors={FLOORS} active={floorId} onChange={setFloor} />
          {!mobile && <AssistantSearchField />}
        </div>
        <div className={styles.map}>
          <FloorMap floorId={floorId} rooms={rooms} selectedRoomId={selected?.id ?? null} highlighted={highlighted} onSelect={(id) => selectRoom(id)} />
          <MapLegend />
          {mobile && <AssistantAskButton />}
        </div>
      </section>
      {showPanel && (
        <RoomPanel room={selected} onClose={clearSelection} onCloseResults={mobile ? () => setResultsHidden(true) : undefined} />
      )}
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
