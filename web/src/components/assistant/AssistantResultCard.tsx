import type { AssistantRoom } from '../../api/types';
import { roomInfo } from '../../utils/rooms';
import { hhmm } from '../../utils/time';
import Button from '../common/Button';
import styles from './AssistantResults.module.css';

const STATUS: Record<string, { fill: string; word: string }> = {
  free: { fill: '--state-free', word: 'Free' },
  booked: { fill: '--state-booked', word: 'Booked' },
  in_use: { fill: '--state-in-use', word: 'In use' },
  checking: { fill: '--state-checking', word: 'Checking the room' },
  offline: { fill: '--state-offline', word: 'Device offline' },
  quiet: { fill: '--open-quiet', word: 'Quiet now' },
  busy: { fill: '--open-busy', word: 'Busy now' },
  full: { fill: '--open-full', word: 'Full now' },
};

function statusLine(r: AssistantRoom): string {
  if (r.status === 'free') return r.freeUntil ? `Free until ${hhmm(r.freeUntil)}` : 'Free for the rest of the day';
  return STATUS[r.status]?.word ?? r.status;
}

type Props = { room: AssistantRoom; onShow: () => void; onBook: () => void };

export default function AssistantResultCard({ room, onShow, onBook }: Props) {
  const bookable = roomInfo(room.roomId)?.type === 'bookable';
  const look = STATUS[room.status] ?? STATUS.offline;

  return (
    <article className={styles.card}>
      <button type="button" className={styles.cardMain} onClick={onShow} aria-label={`${room.name}: show details`}>
        <span className={styles.title}>
          <span className={styles.dot} style={{ background: `var(${look.fill})` }} aria-hidden="true" />
          {room.name}
        </span>
        {room.reason && <span className={styles.reason}>{room.reason}</span>}
        <span className={styles.state}>{statusLine(room)}</span>
      </button>
      <div className={styles.actions}>
        <Button size="sm" onClick={onShow}>
          Show on map
        </Button>
        {bookable && (
          <Button size="sm" variant="primary" onClick={onBook}>
            Book
          </Button>
        )}
      </div>
    </article>
  );
}
