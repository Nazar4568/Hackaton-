import { useDismiss } from '../../hooks/useDismiss';
import Icon from './Icon';
import styles from './ImageLightbox.module.css';

type Props = { src: string; alt: string; onClose: () => void };

/** Bigger view of an image. Esc, the close button or a click on the backdrop closes it. */
export default function ImageLightbox({ src, alt, onClose }: Props) {
  useDismiss(true, onClose);
  return (
    <div className={styles.backdrop} role="dialog" aria-label={alt} onClick={onClose}>
      <img className={styles.image} src={src} alt={alt} onClick={(e) => e.stopPropagation()} />
      <button type="button" className={styles.close} aria-label="Close image" onClick={onClose}>
        <Icon name="close" size={24} />
      </button>
    </div>
  );
}
