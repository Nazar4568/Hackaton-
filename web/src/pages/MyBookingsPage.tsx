import EmptyState from '../components/common/EmptyState';
import PageContainer from '../components/common/PageContainer';

export default function MyBookingsPage() {
  return (
    <PageContainer title="My bookings">
      <EmptyState text="Coming in the next steps." />
    </PageContainer>
  );
}
