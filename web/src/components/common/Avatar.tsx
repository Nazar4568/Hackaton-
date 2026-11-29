import { initials } from '../../utils/format';
import styles from './Avatar.module.css';

type Props = { name: string; staff?: boolean; size?: number };

export default function Avatar({ name, staff = false, size = 32 }: Props) {
  return (
    <span
      className={`${styles.avatar} ${staff ? styles.staff : ''}`}
      style={{ width: size, height: size, fontSize: size * 0.4 }}
      aria-hidden="true"
    >
      {initials(name)}
    </span>
  );
}
