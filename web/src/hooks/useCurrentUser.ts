import { useAppData } from './useAppData';

export function useCurrentUser() {
  const { users, userId, setUserId, demoMode } = useAppData();
  const user = users.find((u) => u.id === userId);
  return { user, users, userId, setUserId, isStaff: user?.role === 'staff', demoMode };
}
