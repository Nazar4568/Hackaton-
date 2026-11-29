import styles from './DeviceOfflineNote.module.css';

export default function DeviceOfflineNote() {
  return (
    <p className={styles.note} role="status">
      Device offline, live data may be outdated
    </p>
  );
}
