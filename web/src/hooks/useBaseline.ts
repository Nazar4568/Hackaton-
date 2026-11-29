// Clean baseline of one room: when it was taken, and "Set clean baseline" with the wait for the photo.
import { useCallback, useEffect, useRef, useState } from 'react';
import { api } from '../api/endpoints';
import { errorMessage } from '../utils/errors';
import { roomName } from '../utils/rooms';
import { useAppData } from './useAppData';
import { useToast } from './useToast';

const WAIT_STEP_MS = 2000;
const WAIT_MAX_MS = 60_000;

export function useBaseline(roomId: string) {
  const { notifications, refresh } = useAppData();
  const { push } = useToast();
  const [baselineAt, setBaselineAt] = useState<string | null>(null);
  const [loaded, setLoaded] = useState(false);
  const [taking, setTaking] = useState(false);
  const started = useRef<{ at: number; before: string | null; failedIds: Set<number> } | null>(null);

  const load = useCallback(async () => {
    try {
      const d = await api.roomDetails(roomId);
      setBaselineAt(d.baselineAt ?? null);
      return d.baselineAt ?? null;
    } finally {
      setLoaded(true);
    }
  }, [roomId]);

  useEffect(() => {
    setLoaded(false);
    void load();
  }, [load]);

  const start = useCallback(async () => {
    // Remember what we wait for before the request, so the watcher below starts with it.
    const failedIds = new Set(notifications.filter((n) => n.type === 'baseline_failed').map((n) => n.id));
    started.current = { at: Date.now(), before: baselineAt, failedIds };
    setTaking(true);
    try {
      await api.setBaseline(roomId);
    } catch (e) {
      started.current = null;
      setTaking(false);
      push(errorMessage(e), 'error');
    }
  }, [roomId, baselineAt, notifications, push]);

  // While the photo is taken: wait for a new baseline, a failure notification, or give up.
  useEffect(() => {
    if (!taking || !started.current) return;
    const timer = setInterval(async () => {
      const s = started.current;
      if (!s) return;
      await refresh();
      const now = await load().catch(() => s.before);
      if (now && now !== s.before) {
        started.current = null;
        setTaking(false);
        push(`Clean baseline saved for ${roomName(roomId)}.`, 'success');
      } else if (Date.now() - s.at > WAIT_MAX_MS) {
        started.current = null;
        setTaking(false);
        push(`No photo from ${roomName(roomId)} yet. Try again in a moment.`, 'error');
      }
    }, WAIT_STEP_MS);
    return () => clearInterval(timer);
  }, [taking, load, refresh, push, roomId]);

  useEffect(() => {
    const s = started.current;
    if (!taking || !s) return;
    const failed = notifications.find((n) => n.type === 'baseline_failed' && n.roomId === roomId && !s.failedIds.has(n.id));
    if (failed) {
      started.current = null;
      setTaking(false);
      push(`People are in ${roomName(roomId)}, the baseline was not changed. Try later.`, 'error');
    }
  }, [notifications, taking, roomId, push]);

  return { baselineAt, loaded, taking, start };
}
