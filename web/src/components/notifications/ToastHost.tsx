import { useToast } from '../../hooks/useToast';
import Icon from '../common/Icon';
import styles from './ToastHost.module.css';

export default function ToastHost() {
  const { toasts, dismiss } = useToast();
  return (
    <div className={styles.host} role="status" aria-live="polite">
      {toasts.map((t) => (
        <div key={t.id} className={`${styles.toast} ${styles[t.kind]}`}>
          <span>{t.text}</span>
          <button type="button" className={styles.close} aria-label="Dismiss" onClick={() => dismiss(t.id)}>
            <Icon name="close" size={16} />
          </button>
        </div>
      ))}
    </div>
  );
}
