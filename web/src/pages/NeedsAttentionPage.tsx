import EmptyState from '../components/common/EmptyState';
import PageContainer from '../components/common/PageContainer';
import Skeleton from '../components/common/Skeleton';
import AttentionCard from '../components/staff/AttentionCard';
import { useNotifications } from '../hooks/useNotifications';
import styles from './NeedsAttentionPage.module.css';

const ACTION_TYPES = ['mess', 'baseline_failed', 'baseline_missing'];

export default function NeedsAttentionPage() {
  const { notifications, loaded, markRead } = useNotifications();
  const open = notifications.filter((n) => n.audience === 'staff' && !n.read && ACTION_TYPES.includes(n.type));

  return (
    <PageContainer title="Needs attention">
      {!loaded ? (
        <Skeleton height={240} radius={16} />
      ) : open.length === 0 ? (
        <EmptyState text="All rooms are fine." />
      ) : (
        <div className={styles.list}>
          {open.map((n) => (
            <AttentionCard key={n.id} n={n} onDone={(x) => markRead(x.id)} />
          ))}
        </div>
      )}
    </PageContainer>
  );
}
