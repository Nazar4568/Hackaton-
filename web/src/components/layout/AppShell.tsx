import { useState, type ReactNode } from 'react';
import { useCurrentUser } from '../../hooks/useCurrentUser';
import { useNotifications } from '../../hooks/useNotifications';
import { useRoomsState } from '../../hooks/useRoomsState';
import type { Page } from '../../hooks/useRoute';
import ActiveBookingStrip from '../booking/ActiveBookingStrip';
import ToastHost from '../notifications/ToastHost';
import ConnectionBanner from './ConnectionBanner';
import Header from './Header';
import type { NavItem } from './NavTabs';
import styles from './AppShell.module.css';

const STUDENT_NAV: NavItem[] = [
  { page: 'map', label: 'Map' },
  { page: 'bookings', label: 'My bookings' },
];
const STAFF_NAV: NavItem[] = [
  { page: 'map', label: 'Map' },
  { page: 'attention', label: 'Needs attention' },
];

export function navFor(isStaff: boolean): NavItem[] {
  return isStaff ? STAFF_NAV : STUDENT_NAV;
}

export default function AppShell({ page, children }: { page: Page; children: ReactNode }) {
  const { isStaff } = useCurrentUser();
  const { unread } = useNotifications();
  const { connectionLost } = useRoomsState();
  const [bellOpen, setBellOpen] = useState(false);

  return (
    <div className={styles.shell}>
      <Header page={page} nav={navFor(isStaff)} unread={unread} bellOpen={bellOpen} onBell={() => setBellOpen((v) => !v)} />
      <ActiveBookingStrip />
      {connectionLost && <ConnectionBanner />}
      <main className={styles.main}>{children}</main>
      <ToastHost />
    </div>
  );
}
