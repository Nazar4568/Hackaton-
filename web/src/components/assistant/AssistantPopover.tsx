import { useEffect, useRef, useState, type KeyboardEvent } from 'react';
import Button from '../common/Button';
import AssistantExamples from './AssistantExamples';
import styles from './AssistantPopover.module.css';

type Props = { initial: string; onSend: (text: string) => void; fullscreen?: boolean; onClose?: () => void };

/** The open assistant: question box, examples and Send. Closing without sending is up to the parent. */
export default function AssistantPopover({ initial, onSend, fullscreen = false, onClose }: Props) {
  const [text, setText] = useState(initial);
  const ref = useRef<HTMLTextAreaElement>(null);

  useEffect(() => {
    ref.current?.focus();
    ref.current?.select();
  }, []);

  const onKey = (e: KeyboardEvent<HTMLTextAreaElement>) => {
    if (e.key === 'Enter' && !e.shiftKey) {
      e.preventDefault();
      if (text.trim()) onSend(text);
    }
  };

  return (
    <div className={`${styles.popover} ${fullscreen ? styles.fullscreen : ''}`} role="dialog" aria-label="Ask for a room">
      {fullscreen && onClose && (
        <div className={styles.topBar}>
          <h2>Ask for a room</h2>
          <Button variant="ghost" onClick={onClose} aria-label="Close">
            Close
          </Button>
        </div>
      )}
      <textarea
        ref={ref}
        className={styles.input}
        rows={3}
        value={text}
        placeholder="Quiet room for 4 at 15:00 for an hour"
        aria-label="Your question"
        onChange={(e) => setText(e.target.value)}
        onKeyDown={onKey}
      />
      <AssistantExamples onPick={onSend} />
      <div className={styles.footer}>
        <span className={styles.caption}>Suggestions by an AI model, check the room before you go.</span>
        <Button variant="primary" disabled={!text.trim()} onClick={() => onSend(text)}>
          Send
        </Button>
      </div>
    </div>
  );
}
