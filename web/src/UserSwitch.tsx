import { useEffect, useState } from 'react';
import { api, errorText, type User } from './api';

const STORAGE_KEY = 'campus.userId';

/** First user: ?user= in the URL, then the last choice, else nobody (read-only). */
export function initialUserId(): string | null {
  return new URLSearchParams(location.search).get('user') ?? localStorage.getItem(STORAGE_KEY);
}

type Props = { userId: string | null; onChange: (id: string | null) => void };

export default function UserSwitch({ userId, onChange }: Props) {
  const [users, setUsers] = useState<User[]>([]);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    api.users().then(setUsers, (e) => setError(errorText(e)));
  }, []);

  const pick = (id: string) => {
    const value = id || null;
    if (value) localStorage.setItem(STORAGE_KEY, value);
    else localStorage.removeItem(STORAGE_KEY);
    onChange(value);
  };

  return (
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
      {error && <span> {error}</span>}
    </label>
  );
}
