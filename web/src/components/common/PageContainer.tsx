import type { ReactNode } from 'react';
import styles from './PageContainer.module.css';

/** Centered column for the list pages (My bookings, Profile, Needs attention). */
export default function PageContainer({ title, children }: { title: string; children: ReactNode }) {
  return (
    <div className={styles.page}>
      <h1 className={styles.title}>{title}</h1>
      {children}
    </div>
  );
}
