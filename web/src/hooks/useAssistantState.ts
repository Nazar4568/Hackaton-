// Owns the assistant request. Used once, inside MapProvider. Components use useAssistant().
import { useCallback, useRef, useState } from 'react';
import { api } from '../api/endpoints';
import type { AssistantAnswer } from '../api/types';
import { errorMessage } from '../utils/errors';

export type AssistantStatus = 'idle' | 'loading' | 'done' | 'error';

export type AssistantState = {
  query: string;
  status: AssistantStatus;
  answer: AssistantAnswer | null;
  error: string | null;
};

const IDLE: AssistantState = { query: '', status: 'idle', answer: null, error: null };

export function useAssistantState() {
  const [state, setState] = useState<AssistantState>(IDLE);
  const seq = useRef(0);

  const ask = useCallback(async (query: string) => {
    const q = query.trim();
    if (!q) return;
    const id = ++seq.current;
    setState({ query: q, status: 'loading', answer: null, error: null });
    try {
      const answer = await api.assistant(q);
      if (id === seq.current) setState({ query: q, status: 'done', answer, error: null });
    } catch (e) {
      if (id === seq.current) setState({ query: q, status: 'error', answer: null, error: errorMessage(e) });
    }
  }, []);

  return { state, ask };
}
