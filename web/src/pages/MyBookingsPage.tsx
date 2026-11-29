import ActiveBookingCard from '../components/booking/ActiveBookingCard';
import UpcomingBookingRow from '../components/booking/UpcomingBookingRow';
import Button from '../components/common/Button';
import EmptyState from '../components/common/EmptyState';
import PageContainer from '../components/common/PageContainer';
import Skeleton from '../components/common/Skeleton';
import { isRunning, isUpcoming, useMyBookings } from '../hooks/useMyBookings';
import { useNow } from '../hooks/useNow';
import { useRoute } from '../hooks/useRoute';
import styles from './MyBookingsPage.module.css';

export default function MyBookingsPage() {
  const { bookings, loaded } = useMyBookings();
  const { navigate } = useRoute();
  const now = useNow(15_000);
  const active = bookings.find((b) => isRunning(b, now));
  const upcoming = bookings.filter((b) => isUpcoming(b, now));

  return (
    <PageContainer title="My bookings">
      {!loaded ? (
        <div className={styles.list}>
          <Skeleton height={160} radius={16} />
          <Skeleton height={64} radius={12} />
        </div>
      ) : !active && upcoming.length === 0 ? (
        <EmptyState text="No bookings yet. Pick a free room on the map.">
          <Button variant="primary" onClick={() => navigate('map')}>
            Open map
          </Button>
        </EmptyState>
      ) : (
        <div className={styles.list}>
          {active && <ActiveBookingCard booking={active} now={now} />}
          {upcoming.length > 0 && (
            <section className={styles.section}>
              <h2 className={styles.heading}>Upcoming</h2>
              <ul className={styles.rows}>
                {upcoming.map((b) => (
                  <UpcomingBookingRow key={b.id} booking={b} />
                ))}
              </ul>
            </section>
          )}
        </div>
      )}
    </PageContainer>
  );
}
