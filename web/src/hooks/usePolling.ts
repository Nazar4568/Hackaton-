import { useEffect, useRef } from 'react';

/** Runs `fn` now and then every `ms`. A change in `deps` restarts the cycle. */
export function usePolling(fn: () => void | Promise<void>, ms: number, deps: unknown[] = []) {
  const saved = useRef(fn);
  saved.current = fn;

  useEffect(() => {
    let alive = true;
    const run = () => {
      if (alive) void saved.current();
    };
    run();
    const timer = setInterval(run, ms);
    return () => {
      alive = false;
      clearInterval(timer);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [ms, ...deps]);
}
