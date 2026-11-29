import type { KeyboardEvent } from 'react';
import { bbox, pointsAttr, type RoomShapeData } from '../../utils/floorplan';
import type { RoomLook } from '../../utils/roomStates';
import type { RoomInfo } from '../../utils/rooms';
import styles from './FloorMap.module.css';

type Props = {
  shape: RoomShapeData;
  room: RoomInfo;
  look: RoomLook;
  selected: boolean;
  highlighted: boolean;
  onSelect: (roomId: string) => void;
};

const CALENDAR =
  'M4 6.5A1.5 1.5 0 0 1 5.5 5h13A1.5 1.5 0 0 1 20 6.5v12a1.5 1.5 0 0 1-1.5 1.5h-13A1.5 1.5 0 0 1 4 18.5ZM4 10h16M8 3v4M16 3v4';

export default function RoomShape({ shape, room, look, selected, highlighted, onSelect }: Props) {
  const box = bbox(shape.polygon);
  const [lx, ly] = shape.label;
  const onKey = (e: KeyboardEvent) => {
    if (e.key === 'Enter' || e.key === ' ') {
      e.preventDefault();
      onSelect(room.id);
    }
  };
  const classes = [styles.room, look.pulse ? styles.pulse : '', look.dashed ? styles.dashed : '', selected ? styles.selected : '', highlighted ? styles.highlighted : '']
    .filter(Boolean)
    .join(' ');

  return (
    <g
      className={classes}
      role="button"
      tabIndex={0}
      aria-pressed={selected}
      aria-label={`${room.name}, ${room.type === 'bookable' ? 'bookable room' : 'open room'}, ${look.word}${look.short.endsWith('ppl') ? `, ${look.short.replace('ppl', 'people')}` : ''}`}
      onClick={() => onSelect(room.id)}
      onKeyDown={onKey}
    >
      <polygon className={styles.fill} points={pointsAttr(shape.polygon)} style={{ fill: `var(${look.fill})` }} />
      <text className={styles.name} x={lx} y={ly - 6} textAnchor="middle">
        {room.name}
      </text>
      <text className={styles.state} x={lx} y={ly + 20} textAnchor="middle">
        {look.short}
      </text>
      {room.type === 'bookable' && (
        <g transform={`translate(${box.maxX - 36} ${box.minY + 12})`} className={styles.icon}>
          <path d={CALENDAR} transform="scale(1)" />
        </g>
      )}
      {shape.live && (
        <g transform={`translate(${box.minX + 16} ${box.minY + 16})`}>
          <rect className={styles.livePill} x={0} y={0} width={58} height={24} rx={12} />
          <circle className={styles.liveDot} cx={14} cy={12} r={5} />
          <text className={styles.liveText} x={24} y={17}>
            LIVE
          </text>
        </g>
      )}
    </g>
  );
}
