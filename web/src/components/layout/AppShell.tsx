import { useCallback, useEffect, useRef, useState, type ReactNode } from 'react';
import { useCurrentUser } from '../../hooks/useCurrentUser';
import { useIsMobile } from '../../hooks/useIsMobile';
import { useNotificationToasts } from '../../hooks/useNotificationToasts';
import { useNotifications } from '../../hooks/useNotifications';
import { useRoomsState } from '../../hooks/useRoomsState';
import type { Page } from '../../hooks/useRoute';
import ActiveBookingStrip from '../booking/ActiveBookingStrip';
import NotificationsPanel from '../notifications/NotificationsPanel';
import ToastHost from '../notifications/ToastHost';
import ConnectionBanner from './ConnectionBanner';
import Header from './Header';
import MobileMenu from './MobileMenu';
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
  const [menuOpen, setMenuOpen] = useState(false);
  const mobile = useIsMobile();
  const panelRef = useRef<HTMLDivElement>(null);
  const closeBell = useCallback(() => setBellOpen(false), []);
  useNotificationToasts();

  // Esc or a click outside closes the notifications. The bell itself toggles them.
  useEffect(() => {
    if (!bellOpen) return;
    const onKey = (e: KeyboardEvent) => e.key === 'Escape' && closeBell();
    const onDown = (e: MouseEvent) => {
      const t = e.target as Element;
      if (!panelRef.current?.contains(t) && !t.closest('[data-bell]') && !t.closest('[role=dialog]')) closeBell();
    };
    document.addEventListener('keydown', onKey);
    document.addEventListener('mousedown', onDown);
    return () => {
      document.removeEventListener('keydown', onKey);
      document.removeEventListener('mousedown', onDown);
    };
  }, [bellOpen, closeBell]);

  return (
    <div className={styles.shell}>
      <Header
        page={page}
        nav={navFor(isStaff)}
        unread={unread}
        bellOpen={bellOpen}
        onBell={() => setBellOpen((v) => !v)}
        mobile={mobile}
        onMenu={() => setMenuOpen(true)}
      />
      {menuOpen && <MobileMenu page={page} nav={navFor(isStaff)} onClose={() => setMenuOpen(false)} />}
      <ActiveBookingStrip />
      {connectionLost && <ConnectionBanner />}
      <main className={styles.main}>{children}</main>
      {bellOpen && <NotificationsPanel onClose={closeBell} panelRef={panelRef} />}
      <ToastHost />
    </div>
  );
}
