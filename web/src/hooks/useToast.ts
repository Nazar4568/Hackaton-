import { useContext } from 'react';
import { ToastContext, type ToastApi } from '../context/ToastContext';

export function useToast(): ToastApi {
  const ctx = useContext(ToastContext);
  if (!ctx) throw new Error('useToast needs ToastProvider');
  return ctx;
}
