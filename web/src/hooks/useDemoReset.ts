import { useCallback, useState } from 'react';
import { api } from '../api/endpoints';
import { errorMessage } from '../utils/errors';
import { useAppData } from './useAppData';
import { useToast } from './useToast';

export function useDemoReset() {
  const { refresh, refreshUsers, demoMode } = useAppData();
  const { push } = useToast();
  const [busy, setBusy] = useState(false);

  const reset = useCallback(async () => {
    setBusy(true);
    try {
      await api.demoReset();
      push('Demo reset. All bookings and notifications are gone, scores are back to 100.', 'success');
    } catch (e) {
      push(errorMessage(e), 'error');
    } finally {
      setBusy(false);
      refreshUsers();
      await refresh();
    }
  }, [push, refresh, refreshUsers]);

  return { reset, busy, available: demoMode };
}
