import type { Booking } from '../../api/types';
import styles from './OutcomeBadge.module.css';

const LABELS: Record<string, { text: string; cls: string }> = {
  on_time: { text: 'on time', cls: 'good' },
  left_early: { text: 'left early', cls: 'warn' },
  overstay: { text: 'overstay', cls: 'warn' },
  no_show: { text: 'no-show', cls: 'bad' },
  cancelled: { text: 'cancelled', cls: 'neutral' },
};

export default function OutcomeBadge({ booking }: { booking: Booking }) {
  const key = booking.state === 'cancelled' ? 'cancelled' : (booking.outcome ?? '');
  const look = LABELS[key] ?? { text: booking.state, cls: 'neutral' };
  return <span className={`${styles.badge} ${styles[look.cls]}`}>{look.text}</span>;
}
