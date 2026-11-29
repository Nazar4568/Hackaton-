import { useEffect, useRef } from 'react';
import { notificationText, notificationTitle } from '../utils/notifications';
import { useAppData } from './useAppData';
import { useToast } from './useToast';

/** Shows a toast for every notification that arrives after the first load. */
export function useNotificationToasts() {
  const { notifications, loaded, userId } = useAppData();
  const { push } = useToast();
  const seen = useRef<Set<number> | null>(null);

  // A new user starts fresh: their existing notifications are not "new".
  useEffect(() => {
    seen.current = null;
  }, [userId]);

  useEffect(() => {
    if (!loaded) return;
    if (seen.current === null) {
      seen.current = new Set(notifications.map((n) => n.id));
      return;
    }
    for (const n of notifications) {
      if (!seen.current.has(n.id)) {
        seen.current.add(n.id);
        if (!n.read) push(`${notificationTitle(n)}: ${notificationText(n)}`, 'info');
      }
    }
  }, [notifications, loaded, push]);
}
