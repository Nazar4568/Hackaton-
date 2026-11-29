import styles from './AssistantPopover.module.css';

export const EXAMPLES = ['Quiet room for 4 now', 'Where can I sit right now?', 'Room for 6 at 15:00 for 1 hour'];

/** Example questions. A click sends the question at once. */
export default function AssistantExamples({ onPick }: { onPick: (text: string) => void }) {
  return (
    <div className={styles.examples} aria-label="Examples">
      {EXAMPLES.map((text) => (
        <button key={text} type="button" className={styles.chip} onClick={() => onPick(text)}>
          {text}
        </button>
      ))}
    </div>
  );
}
