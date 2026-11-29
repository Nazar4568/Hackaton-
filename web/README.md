# Web app

React, Vite, TypeScript. Endpoints it uses: [docs/API.md](../docs/API.md). Screens and flows: [docs/USER_FLOW.md](../docs/USER_FLOW.md).

## Run without Docker

```sh
npm install
npm run dev              # http://localhost:5173, calls the backend on http://localhost:8000
npm run build            # production build into dist/
```

`VITE_API_URL` sets the backend address at build time. Without it the dev server uses `http://localhost:8000`. In Docker it is empty: nginx (`nginx.conf`) serves the build and forwards `/api` to the backend, so the app calls its own origin and works from a phone.

## Structure

| Path | What |
|---|---|
| `src/api/` | HTTP client, one function per endpoint, response types |
| `src/context/` | Shared data (one 5 s poll of rooms, my bookings, notifications), map state, toasts |
| `src/hooks/` | Data and logic for components |
| `src/components/` | Components by area: layout, map, room, booking, assistant, notifications, profile, staff, common |
| `src/pages/` | Map, My bookings, Profile, Needs attention |
| `src/utils/` | Time, formatting, error texts, room state colours, floor plans |
| `src/config/constants.ts` | UI constants. Score values are copied from `backend/app/config.py`, keep both in sync |
| `src/styles/tokens.css` | All colours and sizes |

Rooms come from `shared/rooms.json`, floor plans (one polygon per room) from `shared/floorplan.json`, both imported into the bundle.

Routes: `#/map`, `#/map/<roomId>`, `#/bookings`, `#/profile`, `#/attention` (staff). `?user=u-anna` picks the demo user. Phone layout up to 768 px.
