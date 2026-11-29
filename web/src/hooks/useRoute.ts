// Tiny hash router: #/map, #/map/<roomId>, #/bookings, #/profile, #/attention.
import { useCallback, useEffect, useState } from 'react';

export type Page = 'map' | 'bookings' | 'profile' | 'attention';
const PAGES: Page[] = ['map', 'bookings', 'profile', 'attention'];

export type Route = { page: Page; roomId: string | null };

function parse(hash: string): Route {
  const [, page, roomId] = hash.replace(/^#/, '').split('/');
  return { page: PAGES.includes(page as Page) ? (page as Page) : 'map', roomId: roomId || null };
}

export function routeHref(page: Page, roomId?: string | null): string {
  return roomId ? `#/${page}/${roomId}` : `#/${page}`;
}

export function useRoute() {
  const [route, setRoute] = useState<Route>(() => parse(location.hash));

  useEffect(() => {
    const onChange = () => setRoute(parse(location.hash));
    window.addEventListener('hashchange', onChange);
    return () => window.removeEventListener('hashchange', onChange);
  }, []);

  const navigate = useCallback((page: Page, roomId?: string | null) => {
    location.hash = routeHref(page, roomId);
  }, []);

  return { ...route, navigate };
}
