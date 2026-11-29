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

## Status

One page without styles:

- user switcher in the header (sends `X-User-Id`, remembered in the browser, `?user=u-anna` in the URL picks one);
- table of rooms per floor (online, status, people or occupied, noise), polled every 5 s;
- booking form: room, day, start slot, duration. Taken slots are shown and can not be picked. If less than 15 min are left in the running slot, the form offers to book until the end of the next slot ("Only 10 min left in this slot. Book until 15:00?");
- my bookings with Cancel (before start), Extend +30 min and I am leaving now (while it runs). Loaded on user change and after every action.
