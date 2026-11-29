import { routeHref, type Page } from '../../hooks/useRoute';
import BellButton from './BellButton';
import NavTabs, { type NavItem } from './NavTabs';
import UserMenu from './UserMenu';
import styles from './Header.module.css';

type Props = {
  page: Page;
  nav: NavItem[];
  unread: number;
  bellOpen: boolean;
  onBell: () => void;
};

export default function Header({ page, nav, unread, bellOpen, onBell }: Props) {
  return (
    <header className={styles.header}>
      <a href={routeHref('map')} className={styles.logo} title="Campus Room Assistant" aria-label="Campus Room Assistant, go to map">
        CRA
      </a>
      <div className={styles.center}>
        <NavTabs items={nav} active={page} />
      </div>
      <div className={styles.right}>
        <BellButton unread={unread} open={bellOpen} onClick={onBell} />
        <a href={routeHref('profile')} className={`${styles.profile} ${page === 'profile' ? styles.profileActive : ''}`}>
          Profile
        </a>
        <UserMenu />
      </div>
    </header>
  );
}
