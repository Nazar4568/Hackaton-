import { useContext } from 'react';
import { AppDataContext, type AppData } from '../context/AppDataContext';

/** Raw access to the shared data. Prefer the narrower hooks in this folder. */
export function useAppData(): AppData {
  const ctx = useContext(AppDataContext);
  if (!ctx) throw new Error('useAppData needs AppDataProvider');
  return ctx;
}
