// State of the map page in one place: floor, selected room and what the side panel shows.
// The selected room lives in the URL (#/map/<roomId>), so a link opens the right room.
import { createContext, useCallback, useMemo, useState, type ReactNode } from 'react';
import { useAssistantState, type AssistantState } from '../hooks/useAssistantState';
import { useRoute } from '../hooks/useRoute';
import { FLOORS, roomInfo, type RoomInfo } from '../utils/rooms';

export type SelectOptions = { focusBooking?: boolean };

export type MapState = {
  floorId: string;
  setFloor: (floorId: string) => void;
  selected: RoomInfo | null;
  selectRoom: (roomId: string, opts?: SelectOptions) => void;
  clearSelection: () => void;
  /** Set when the panel should open straight on the booking block. Cleared once used. */
  focusBooking: boolean;
  consumeFocusBooking: () => void;
  /** Rooms drawn with an extra highlight, for example "Show all free rooms". */
  highlighted: Set<string>;
  setHighlighted: (ids: Set<string>) => void;
  /** Room finder. The panel shows its results while no room is selected. */
  assistant: AssistantState;
  askAssistant: (query: string) => Promise<void>;
  hasResults: boolean;
  backToResults: () => void;
};

export const MapContext = createContext<MapState | null>(null);

export function MapProvider({ children }: { children: ReactNode }) {
  const { roomId, navigate } = useRoute();
  const selected = roomId ? (roomInfo(roomId) ?? null) : null;
  const [floorChoice, setFloorChoice] = useState(FLOORS[0]?.id ?? '');
  const [focusBooking, setFocusBooking] = useState(false);
  const [highlighted, setHighlighted] = useState<Set<string>>(new Set());
  const { state: assistant, ask } = useAssistantState();

  // The floor of the selected room wins, so a link to a room opens its floor.
  const floorId = selected?.floorId ?? floorChoice;

  const setFloor = useCallback(
    (id: string) => {
      setFloorChoice(id);
      if (selected && selected.floorId !== id) navigate('map');
    },
    [selected, navigate],
  );

  const selectRoom = useCallback(
    (id: string, opts: SelectOptions = {}) => {
      const room = roomInfo(id);
      if (!room) return;
      setFloorChoice(room.floorId);
      setFocusBooking(Boolean(opts.focusBooking));
      navigate('map', id);
    },
    [navigate],
  );

  const clearSelection = useCallback(() => navigate('map'), [navigate]);

  // A new question shows its results in the panel, so the selected room is closed.
  const askAssistant = useCallback(
    async (query: string) => {
      setHighlighted(new Set());
      navigate('map');
      await ask(query);
    },
    [ask, navigate],
  );
  const consumeFocusBooking = useCallback(() => setFocusBooking(false), []);

  const value = useMemo<MapState>(
    () => ({
      floorId,
      setFloor,
      selected,
      selectRoom,
      clearSelection,
      focusBooking,
      consumeFocusBooking,
      highlighted,
      setHighlighted,
      assistant,
      askAssistant,
      hasResults: assistant.status !== 'idle',
      backToResults: clearSelection,
    }),
    [floorId, setFloor, selected, selectRoom, clearSelection, focusBooking, consumeFocusBooking, highlighted, assistant, askAssistant],
  );

  return <MapContext.Provider value={value}>{children}</MapContext.Provider>;
}
