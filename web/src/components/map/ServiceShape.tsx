import { pointsAttr, type ServiceShapeData } from '../../utils/floorplan';
import styles from './FloorMap.module.css';

/** Corridor, stairs, WC, rooms without a sensor. Grey and not clickable. */
export default function ServiceShape({ shape }: { shape: ServiceShapeData }) {
  const [lx, ly] = shape.label;
  return (
    <g className={shape.kind === 'corridor' ? styles.corridor : styles.service} aria-hidden="true">
      <polygon points={pointsAttr(shape.polygon)} />
      <text x={lx} y={ly + 5} textAnchor="middle">
        {shape.name}
      </text>
    </g>
  );
}
