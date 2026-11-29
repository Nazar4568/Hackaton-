import { useState } from 'react';
import { useImage } from '../../hooks/useImage';
import ImageLightbox from '../common/ImageLightbox';
import Skeleton from '../common/Skeleton';
import styles from './NotificationItem.module.css';

type Props = { path: string; alt: string; wide?: boolean };

/** Thumbnail from the API. A click opens it bigger. */
export default function NotificationImage({ path, alt, wide = false }: Props) {
  const { src, failed } = useImage(path);
  const [open, setOpen] = useState(false);
  if (failed) return null;
  if (!src) return <Skeleton width={wide ? '100%' : 96} height={wide ? 180 : 96} radius={10} />;
  return (
    <>
      <button type="button" className={`${styles.thumb} ${wide ? styles.wide : ''}`} aria-label={`Open picture: ${alt}`} onClick={() => setOpen(true)}>
        <img src={src} alt={alt} />
      </button>
      {open && <ImageLightbox src={src} alt={alt} onClose={() => setOpen(false)} />}
    </>
  );
}
