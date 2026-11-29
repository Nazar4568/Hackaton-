import { useCallback, useRef, useState } from 'react';
import { useCurrentUser } from '../../hooks/useCurrentUser';
import { useDemoReset } from '../../hooks/useDemoReset';
import { useDismiss } from '../../hooks/useDismiss';
import Avatar from '../common/Avatar';
import Icon from '../common/Icon';
import styles from './UserMenu.module.css';

/** Demo user switcher. The only place in the app where the user can be changed. */
export default function UserMenu({ compact = false }: { compact?: boolean }) {
  const { user, users, userId, setUserId } = useCurrentUser();
  const { reset, busy, available } = useDemoReset();
  const [open, setOpen] = useState(false);
  const ref = useRef<HTMLDivElement>(null);
  const close = useCallback(() => setOpen(false), []);
  useDismiss(open, close, ref);

  const name = user?.name ?? '…';

  return (
    <div className={styles.wrap} ref={ref}>
      <button
        type="button"
        className={styles.trigger}
        aria-haspopup="menu"
        aria-expanded={open}
        aria-label={`Demo user: ${name}. Switch user`}
        onClick={() => setOpen((v) => !v)}
      >
        <Avatar name={name} staff={user?.role === 'staff'} />
        {!compact && <span className={styles.name}>{name}</span>}
        {!compact && <Icon name="chevron-down" size={16} />}
      </button>
      {open && (
        <div className={styles.menu} role="menu">
          <p className={styles.caption}>Demo user</p>
          {users.map((u) => (
            <button
              key={u.id}
              type="button"
              role="menuitemradio"
              aria-checked={u.id === userId}
              className={`${styles.item} ${u.id === userId ? styles.current : ''}`}
              onClick={() => {
                setUserId(u.id);
                close();
              }}
            >
              <Avatar name={u.name} staff={u.role === 'staff'} size={28} />
              <span className={styles.itemText}>
                <span>{u.name}</span>
                <span className={styles.role}>{u.role === 'staff' ? 'Staff' : 'Student'}</span>
              </span>
              {u.id === userId && <Icon name="check" size={18} />}
            </button>
          ))}
          {available && (
            <button
              type="button"
              role="menuitem"
              className={styles.reset}
              disabled={busy}
              onClick={async () => {
                await reset();
                close();
              }}
            >
              {busy ? 'Resetting…' : 'Reset demo'}
            </button>
          )}
        </div>
      )}
    </div>
  );
}
