import styles from './ConnectionBanner.module.css';

export default function ConnectionBanner() {
  return (
    <div className={styles.banner} role="status">
      Connection lost, retrying…
    </div>
  );
}
