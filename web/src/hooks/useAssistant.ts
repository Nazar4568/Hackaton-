import { useMapState } from './useMapState';

/** Room finder state and actions, shared by the search field and the side panel. */
export function useAssistant() {
  const { assistant, askAssistant, hasResults, backToResults } = useMapState();
  return { ...assistant, ask: askAssistant, hasResults, backToResults };
}
