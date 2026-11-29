import { useContext } from 'react';
import { MapContext, type MapState } from '../context/MapContext';

export function useMapState(): MapState {
  const ctx = useContext(MapContext);
  if (!ctx) throw new Error('useMapState needs MapProvider');
  return ctx;
}
