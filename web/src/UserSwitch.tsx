import type { User } from './api';

const STORAGE_KEY = 'campus.userId';

/** First user: ?user= in the URL, then the last choice, else nobody (read-only). */
export function initialUserId(): string | null {
  return new URLSearchParams(location.search).get('user') ?? localStorage.getItem(STORAGE_KEY);
}

type Props = { users: User[]; userId: string | null; onChange: (id: string | null) => void };

export default function UserSwitch({ users, userId, onChange }: Props) {
  const pick = (id: string) => {
    const value = id || null;
    if (value) localStorage.setItem(STORAGE_KEY, value);
    else localStorage.removeItem(STORAGE_KEY);
    onChange(value);
  };
  const me = users.find((u) => u.id === userId);

  return (
    <span>
      <label>
        User:{' '}
        <select value={userId ?? ''} onChange={(e) => pick(e.target.value)}>
          <option value="">nobody (read-only)</option>
          {users.map((u) => (
            <option key={u.id} value={u.id}>
              {u.name} ({u.role})
            </option>
          ))}
        </select>
      </label>
      {me && <span data-testid="score"> Reliability score: {me.score}</span>}
    </span>
  );
}
