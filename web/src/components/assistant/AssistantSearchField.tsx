import { useCallback, useRef, useState } from 'react';
import { useAssistant } from '../../hooks/useAssistant';
import { useDismiss } from '../../hooks/useDismiss';
import AssistantPopover from './AssistantPopover';
import styles from './AssistantSearchField.module.css';

/** Compact search field above the map. Focus opens the assistant below it. */
export default function AssistantSearchField() {
  const { query, ask } = useAssistant();
  const [open, setOpen] = useState(false);
  const ref = useRef<HTMLDivElement>(null);
  const close = useCallback(() => setOpen(false), []);
  useDismiss(open, close, ref);

  const send = (text: string) => {
    close();
    void ask(text);
  };

  return (
    <div className={styles.wrap} ref={ref}>
      <button
        type="button"
        className={`${styles.field} ${query ? styles.filled : ''}`}
        aria-haspopup="dialog"
        aria-expanded={open}
        onClick={() => setOpen(true)}
        onFocus={() => setOpen(true)}
      >
        <svg className={styles.icon} viewBox="0 0 24 24" width="20" height="20" aria-hidden="true">
          <path d="M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14Zm9 16-4-4" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" />
        </svg>
        <span className={styles.text}>{query || 'Ask for a room…'}</span>
      </button>
      {open && <AssistantPopover initial={query} onSend={send} />}
    </div>
  );
}
