import { TransformComponent, TransformWrapper } from 'react-zoom-pan-pinch';
import type { RoomState } from '../../api/types';
import { floorPlan, isRoomShape } from '../../utils/floorplan';
import { roomLook } from '../../utils/roomStates';
import { roomInfo } from '../../utils/rooms';
import MapControls from './MapControls';
import RoomShape from './RoomShape';
import ServiceShape from './ServiceShape';
import styles from './FloorMap.module.css';

type Props = {
  floorId: string;
  rooms: Record<string, RoomState>;
  selectedRoomId: string | null;
  highlighted: Set<string>;
  onSelect: (roomId: string) => void;
};

export default function FloorMap({ floorId, rooms, selectedRoomId, highlighted, onSelect }: Props) {
  const plan = floorPlan(floorId);
  if (!plan) return null;
  const [x, y, w, h] = plan.viewBox;

  return (
    <div className={styles.wrap}>
      <TransformWrapper key={floorId} minScale={1} maxScale={4} centerOnInit doubleClick={{ disabled: true }} wheel={{ step: 0.15 }}>
        <MapControls />
        <TransformComponent wrapperClass={styles.viewport} contentClass={styles.content}>
          <svg className={styles.svg} viewBox={`${x} ${y} ${w} ${h}`} preserveAspectRatio="xMidYMid meet" role="group" aria-label="Floor plan">
            <rect className={styles.building} x={x + 6} y={y + 6} width={w - 12} height={h - 12} rx={18} />
            {plan.shapes.map((shape, i) => {
              if (!isRoomShape(shape)) return <ServiceShape key={`s${i}`} shape={shape} />;
              const room = roomInfo(shape.roomId);
              if (!room) return null;
              return (
                <RoomShape
                  key={shape.roomId}
                  shape={shape}
                  room={room}
                  look={roomLook(room, rooms[shape.roomId])}
                  selected={shape.roomId === selectedRoomId}
                  highlighted={highlighted.has(shape.roomId)}
                  onSelect={onSelect}
                />
              );
            })}
          </svg>
        </TransformComponent>
      </TransformWrapper>
    </div>
  );
}
