# Web app

React, Vite, TypeScript. API: [context/API.md](../context/API.md).

- Rooms and floors come from `shared/rooms.json`, imported into the bundle.
- Floor plans go into `public/floors/<floor>.svg`. Every room shape has `id` equal to its `roomId`.
- The app polls `GET /api/rooms/state` (and later `GET /api/notifications`) every 5 s.
- The backend URL is `VITE_API_URL` (default `http://localhost:8000`). It is read at build time.

## Run

```sh
npm install
npm run dev            # http://localhost:5173
```

In Docker: `docker compose up web` from the repo root. Then the app is on http://localhost:5173.

## Structure

| Folder | What |
|---|---|
| `src/api/` | HTTP client, one function per endpoint, response types |
| `src/context/` | Shared data (one 5 s poll of rooms, my bookings, notifications), map state, toasts |
| `src/hooks/` | Data and logic for components (bookings, slots, baseline, assistant, active booking strip) |
| `src/components/` | Presentational components by area: layout, map, room, booking, assistant, notifications, profile, staff, common |
| `src/pages/` | Map, My bookings, Profile, Needs attention |
| `src/utils/` | Time, formatting, error texts, room state colours, floor plans |
| `src/styles/tokens.css` | All colours and sizes |

Pages: `#/map` (and `#/map/<roomId>` for a selected room), `#/bookings`, `#/profile`, `#/attention` (staff). `?user=u-anna` in the URL picks the demo user.

## Status

Done: map, room panel with booking, room finder, active booking strip, My bookings, notifications, profile, staff view, mobile layout (up to 768 px).
