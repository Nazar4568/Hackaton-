import type { ReactNode } from 'react';
import styles from './InfoRow.module.css';

/** "Label   value" line in the room panel. */
export default function InfoRow({ label, children }: { label: string; children: ReactNode }) {
  return (
    <div className={styles.row}>
      <span className={styles.label}>{label}</span>
      <span className={styles.value}>{children}</span>
    </div>
  );
}
