import { routeHref, type Page } from '../../hooks/useRoute';
import styles from './NavTabs.module.css';

export type NavItem = { page: Page; label: string };

type Props = { items: NavItem[]; active: Page; vertical?: boolean; onNavigate?: () => void };

export default function NavTabs({ items, active, vertical = false, onNavigate }: Props) {
  return (
    <nav aria-label="Main" className={vertical ? styles.vertical : styles.tabs}>
      {items.map((item) => (
        <a
          key={item.page}
          href={routeHref(item.page)}
          className={`${styles.tab} ${item.page === active ? styles.active : ''}`}
          aria-current={item.page === active ? 'page' : undefined}
          onClick={onNavigate}
        >
          {item.label}
        </a>
      ))}
    </nav>
  );
}
