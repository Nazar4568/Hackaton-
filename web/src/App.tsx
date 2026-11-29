import AppShell from './components/layout/AppShell';
import { useCurrentUser } from './hooks/useCurrentUser';
import { useRoute } from './hooks/useRoute';
import MapPage from './pages/MapPage';
import MyBookingsPage from './pages/MyBookingsPage';
import NeedsAttentionPage from './pages/NeedsAttentionPage';
import ProfilePage from './pages/ProfilePage';

export default function App() {
  const { page } = useRoute();
  const { isStaff } = useCurrentUser();
  // Each role sees its own second page. A link to the other one falls back to the map.
  const shown = (page === 'bookings' && isStaff) || (page === 'attention' && !isStaff) ? 'map' : page;

  return (
    <AppShell page={shown}>
      {shown === 'map' && <MapPage />}
      {shown === 'bookings' && <MyBookingsPage />}
      {shown === 'profile' && <ProfilePage />}
      {shown === 'attention' && <NeedsAttentionPage />}
    </AppShell>
  );
}
