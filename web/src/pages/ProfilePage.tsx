import Avatar from '../components/common/Avatar';
import PageContainer from '../components/common/PageContainer';
import Skeleton from '../components/common/Skeleton';
import BookingHistory from '../components/profile/BookingHistory';
import ScoreRing from '../components/profile/ScoreRing';
import ScoreRules from '../components/profile/ScoreRules';
import { useCurrentUser } from '../hooks/useCurrentUser';
import { usePastBookings } from '../hooks/usePastBookings';
import styles from './ProfilePage.module.css';

export default function ProfilePage() {
  const { user, isStaff } = useCurrentUser();
  const { past, loaded } = usePastBookings();

  if (!user) {
    return (
      <PageContainer title="Profile">
        <Skeleton height={180} radius={16} />
      </PageContainer>
    );
  }

  return (
    <PageContainer title="Profile">
      <div className={styles.top}>
        <div className={styles.who}>
          <Avatar name={user.name} staff={isStaff} size={64} />
          <div>
            <p className={styles.name}>{user.name}</p>
            <p className={styles.role}>{isStaff ? 'Facility staff' : 'Student'}</p>
          </div>
        </div>
        {!isStaff && (
          <div className={styles.score}>
            <ScoreRing score={user.score} />
            <ScoreRules />
          </div>
        )}
      </div>
      {!isStaff && (loaded ? <BookingHistory bookings={past} /> : <Skeleton height={64} radius={12} />)}
    </PageContainer>
  );
}
