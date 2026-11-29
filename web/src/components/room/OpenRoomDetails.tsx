import type { OpenRoomState } from '../../api/types';
import { noiseWord } from '../../utils/format';
import { openLevel } from '../../utils/roomStates';
import InfoRow from './InfoRow';
import OccupancyScale from './OccupancyScale';
import styles from './RoomPanel.module.css';

export default function OpenRoomDetails({ state }: { state: OpenRoomState | undefined }) {
  const noise = noiseWord(state?.noise);
  return (
    <div className={styles.section}>
      <OccupancyScale level={openLevel(state?.busy ?? 0)} />
      <div>
        <InfoRow label="People now">{state?.people ?? '–'}</InfoRow>
        <InfoRow label="Noise">{noise ?? '–'}</InfoRow>
      </div>
      <p className={styles.note}>No booking needed, just walk in.</p>
    </div>
  );
}
