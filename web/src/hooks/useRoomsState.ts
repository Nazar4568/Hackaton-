import { useAppData } from './useAppData';

export function useRoomsState() {
  const { rooms, loaded, connectionLost } = useAppData();
  return { rooms, loaded, connectionLost };
}
