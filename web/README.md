# Web app

React web app. Floor plans are in `public/floors/<floor>.svg`, every room shape has `id` equal to its `roomId` from `shared/rooms.json`. The app polls `GET /api/rooms/state` and `GET /api/notifications` every 5 s. API: [docs/API.md](../docs/API.md).
