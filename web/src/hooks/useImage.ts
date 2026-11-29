import { useEffect, useState } from 'react';
import { fetchImage } from '../api/client';

/** Blob URL of an API image that needs X-User-Id. Revoked when no longer used. */
export function useImage(path: string | null) {
  const [src, setSrc] = useState<string | null>(null);
  const [failed, setFailed] = useState(false);

  useEffect(() => {
    if (!path) return;
    let url: string | null = null;
    let alive = true;
    fetchImage(path).then(
      (u) => {
        url = u;
        if (alive) setSrc(u);
        else URL.revokeObjectURL(u);
      },
      () => alive && setFailed(true),
    );
    return () => {
      alive = false;
      if (url) URL.revokeObjectURL(url);
    };
  }, [path]);

  return { src, failed };
}
