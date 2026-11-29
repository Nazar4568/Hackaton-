import { useCallback, useState } from 'react';

/** A boolean kept in localStorage. Storage can be blocked (private mode), then it lives only in memory. */
export function useStoredFlag(key: string, initial: boolean): [boolean, (v: boolean) => void] {
  const [value, setValue] = useState<boolean>(() => {
    try {
      const raw = localStorage.getItem(key);
      return raw === null ? initial : raw === '1';
    } catch {
      return initial;
    }
  });

  const set = useCallback(
    (v: boolean) => {
      setValue(v);
      try {
        localStorage.setItem(key, v ? '1' : '0');
      } catch {
        // not remembered, fine
      }
    },
    [key],
  );

  return [value, set];
}
