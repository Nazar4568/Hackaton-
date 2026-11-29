import { useDemoReset } from '../../hooks/useDemoReset';
import { useDismiss } from '../../hooks/useDismiss';
import type { Page } from '../../hooks/useRoute';
import Button from '../common/Button';
import Icon from '../common/Icon';
import NavTabs, { type NavItem } from './NavTabs';
import styles from './MobileMenu.module.css';

type Props = { page: Page; nav: NavItem[]; onClose: () => void };

/** Burger menu on phones: pages, profile and the demo reset. */
export default function MobileMenu({ page, nav, onClose }: Props) {
  const { reset, busy, available } = useDemoReset();
  useDismiss(true, onClose);
  return (
    <div className={styles.backdrop} onClick={onClose}>
      <aside className={styles.menu} role="dialog" aria-label="Menu" onClick={(e) => e.stopPropagation()}>
        <div className={styles.top}>
          <span className={styles.logo}>CRA</span>
          <button type="button" className={styles.close} aria-label="Close menu" onClick={onClose}>
            <Icon name="close" />
          </button>
        </div>
        <NavTabs items={[...nav, { page: 'profile', label: 'Profile' }]} active={page} vertical onNavigate={onClose} />
        {available && (
          <Button
            className={styles.reset}
            disabled={busy}
            onClick={async () => {
              await reset();
              onClose();
            }}
          >
            {busy ? 'Resetting…' : 'Reset demo'}
          </Button>
        )}
      </aside>
    </div>
  );
}
