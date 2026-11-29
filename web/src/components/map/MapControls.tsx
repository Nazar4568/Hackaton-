import { useControls } from 'react-zoom-pan-pinch';
import Icon from '../common/Icon';
import styles from './MapControls.module.css';

/** Zoom in, zoom out and fit. Must be rendered inside TransformWrapper. */
export default function MapControls() {
  const { zoomIn, zoomOut, resetTransform } = useControls();
  return (
    <div className={styles.controls}>
      <button type="button" aria-label="Zoom in" onClick={() => zoomIn()}>
        <Icon name="plus" />
      </button>
      <button type="button" aria-label="Zoom out" onClick={() => zoomOut()}>
        <Icon name="minus" />
      </button>
      <button type="button" aria-label="Fit the map" onClick={() => resetTransform()}>
        <Icon name="fit" />
      </button>
    </div>
  );
}
