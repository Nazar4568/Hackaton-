import { useState } from 'react';
import { useAssistant } from '../../hooks/useAssistant';
import AssistantPopover from './AssistantPopover';
import styles from './AssistantAskButton.module.css';

/** Floating "Ask" button on phones. Opens the assistant on the whole screen. */
export default function AssistantAskButton() {
  const { query, ask } = useAssistant();
  const [open, setOpen] = useState(false);
  return (
    <>
      <button type="button" className={styles.fab} onClick={() => setOpen(true)} aria-haspopup="dialog">
        Ask
      </button>
      {open && (
        <AssistantPopover
          fullscreen
          initial={query}
          onClose={() => setOpen(false)}
          onSend={(text) => {
            setOpen(false);
            void ask(text);
          }}
        />
      )}
    </>
  );
}
