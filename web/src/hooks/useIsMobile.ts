import { useEffect, useState } from 'react';
import { MOBILE_MAX_PX } from '../config/constants';

/** True on narrow screens (phones). Follows window resizes. */
export function useIsMobile(): boolean {
  const query = `(max-width: ${MOBILE_MAX_PX}px)`;
  const [mobile, setMobile] = useState(() => window.matchMedia(query).matches);
  useEffect(() => {
    const mql = window.matchMedia(query);
    const onChange = () => setMobile(mql.matches);
    mql.addEventListener('change', onChange);
    return () => mql.removeEventListener('change', onChange);
  }, [query]);
  return mobile;
}
