import type { ReactNode } from 'react';
import styles from './EmptyState.module.css';

export default function EmptyState({ text, children }: { text: string; children?: ReactNode }) {
  return (
    <div className={styles.empty}>
      <p>{text}</p>
      {children}
    </div>
  );
}
