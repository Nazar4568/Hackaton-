import { useCallback } from 'react';
import { api } from '../api/endpoints';
import { useAppData } from './useAppData';

export function useNotifications() {
  const { notifications, loaded, refresh } = useAppData();
  const unread = notifications.filter((n) => !n.read).length;

  const markRead = useCallback(
    async (id: number) => {
      try {
        await api.markRead(id);
      } finally {
        await refresh();
      }
    },
    [refresh],
  );

  const markAllRead = useCallback(async () => {
    try {
      await Promise.all(notifications.filter((n) => !n.read).map((n) => api.markRead(n.id)));
    } finally {
      await refresh();
    }
  }, [notifications, refresh]);

  return { notifications, unread, loaded, markRead, markAllRead };
}
