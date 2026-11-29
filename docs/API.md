# REST API (v1)

REST API between the backend and the web app. The device side is in [CONTRACT.md](CONTRACT.md), how it all connects in [COMMUNICATION.md](COMMUNICATION.md). Interactive docs of the running backend: http://localhost:8000/docs.

## 1. Basics

| Item | Value |
|---|---|
| Base path | `/api` |
| Format | JSON, UTF-8 |
| Time | ISO 8601 in UTC, for example `2026-11-28T15:30:00Z` |
| Booking slots | 30 minutes. `start` and `end` must be on :00 or :30 |
| Who is calling | Header `X-User-Id: u-anna`. No login, this only picks the demo user. Missing header means read-only |
| Live updates | The web app polls `GET /api/rooms/state`, `GET /api/bookings?mine=true` and `GET /api/notifications` every 5 s |
| From a phone | The web container forwards `/api` to the backend, so the app always calls its own origin |
| Errors | HTTP status plus `{ "error": { "code": "slot_taken", "message": "..." } }`. A missing or malformed field in the body, path or query gives `400 bad_request` |

## 2. Static data in the repo

Rooms and floor plans do not change, so they are not fetched from the backend.

- `shared/rooms.json` is the only list of rooms. The web app imports it into the bundle. The backend seeds its database from it on start.
- `shared/floorplan.json` holds the floor plans: one polygon per room (`roomId` equal to the id in `rooms.json`) plus service areas without a device (stairs, WC, corridor).

`rooms.json`

```json
{
  "floors": [
    { "id": "a-2", "name": "Building A, floor 2", "order": 2, "svg": "a-2.svg" }
  ],
  "rooms": [
    { "id": "a-2-14", "name": "A 2.14", "floorId": "a-2", "type": "bookable", "capacity": 8 },
    { "id": "a-2-01", "name": "A 2.01 Library", "floorId": "a-2", "type": "open", "capacity": 40 }
  ]
}
```

`roomId` is the same id as in the MQTT topics.

## 3. Room types and their state

Both types share `id`, `name`, `floorId`, `type`, `capacity`. The live state is different.

**Open room** (`type: "open"`). No status, the exact count is shown.

```json
{ "id": "a-2-01", "type": "open", "online": true, "people": 12, "busy": 1, "noise": 47.5, "updatedAt": "2026-11-28T15:30:10Z" }
```

**Bookable room** (`type: "bookable"`). Only whether someone is there, never how many. Has a status.

```json
{ "id": "a-2-14", "type": "bookable", "online": true, "occupied": false, "status": "booked", "noise": 38.0, "updatedAt": "2026-11-28T15:30:10Z" }
```

| Field | Meaning |
|---|---|
| `online` | Device sent `status: online` and telemetry in the last 30 s |
| `people` | Exact count from the device (open rooms only) |
| `busy` | 0 empty, 1 a few, 2 about half, 3 full (open rooms only) |
| `occupied` | `people > 0` on the device (bookable rooms only) |
| `noise` | Relative noise level from the device, good for comparing rooms |

**Status of a bookable room.** The backend computes it, it is not stored.

| `status` | When |
|---|---|
| `free` | No active booking |
| `booked` | A booking is active, nobody has come yet |
| `in_use` | A booking is active and the room is occupied |
| `checking` | A booking ended and its room check is waiting for an empty room or running |
| `offline` | The device is offline |

## 4. Rooms

### `GET /api/rooms/state`

State of all rooms, for colouring the map. Polled every 5 s.

```json
{ "rooms": [ { "id": "a-2-01", "type": "open", "...": "..." }, { "id": "a-2-14", "type": "bookable", "...": "..." } ] }
```

### `GET /api/rooms/:id`

Everything the side panel needs after a click on a room.

```json
{
  "room": { "id": "a-2-14", "name": "A 2.14", "floorId": "a-2", "type": "bookable", "capacity": 8 },
  "state": { "online": true, "occupied": false, "status": "free", "noise": 38.0, "updatedAt": "2026-11-28T15:30:10Z" },
  "today": [ { "start": "2026-11-28T16:00:00Z", "end": "2026-11-28T17:00:00Z", "mine": true, "bookingId": 42 } ],
  "forecast": [ { "hour": "2026-11-28T17:00:00Z", "busy": 2 } ]
}
```

`today` and `baselineAt` (time of the clean baseline photo, `null` if there is none) are only for bookable rooms. Other people's bookings come without `bookingId`. `forecast` is always an empty list for now (Planned).

### `GET /api/rooms/:id/bookings?from=...&to=...`

Taken slots of a bookable room for the calendar. At most 14 days.

```json
{ "slots": [ { "start": "2026-11-29T09:00:00Z", "end": "2026-11-29T10:30:00Z", "mine": false } ] }
```

## 5. Bookings

Stored in their own table with `roomId`. The database refuses overlapping bookings of the same room.

```json
{
  "id": 42, "roomId": "a-2-14", "userId": "u-anna",
  "start": "2026-11-28T16:00:00Z", "end": "2026-11-28T17:00:00Z",
  "state": "active", "checkInAt": "2026-11-28T16:04:00Z", "endedAt": null, "outcome": null,
  "checkStatus": null, "scoreDelta": null
}
```

`scoreDelta` is how many reliability points this booking changed (`2`, `-5`, `-15`, `0` at the cap), `null` while it has no outcome or when the outcome did not count (a booking too short for the no-show window, an offline device).

`checkStatus` is the room check after the booking: `null` (not needed yet, or never, for example after a no-show), `pending` (waiting for the room to be empty), `running` (photo requested or in the models), `done`, `skipped` (the next booking was already in the room), `error` (no photo after 3 tries, or the check failed). `error` and `skipped` do not change the reliability score.

| `state` | Meaning |
|---|---|
| `scheduled` | Not started yet |
| `active` | Between `start` and `end` |
| `completed` | Ended normally or early |
| `no_show` | Nobody came within 15 min of `start`, or nobody came before the end. The room was released, no room check |
| `cancelled` | Cancelled by the user before `start` |

`outcome` is set when the booking ends: `on_time`, `left_early`, `overstay`, `no_show`. A short break (people back within 10 min) is not an outcome, such a booking ends as `on_time`. Ending a booking with `POST /api/bookings/:id/end` gives `on_time`. `left_early` means the room was left empty for more than 10 min without ending the booking.

| Endpoint | Body | Result |
|---|---|---|
| `GET /api/bookings?mine=true` | | `{ "bookings": [ ... ] }`, my current bookings, soonest first: scheduled and active ones, plus ones whose room check is not over or that ended in the last 10 min (so the app can show how the booking ended) |
| `GET /api/bookings?mine=true&past=true` | | My finished bookings (`completed`, `no_show`, `cancelled`), newest first, with `outcome` and `scoreDelta`. For the history in the profile |
| `POST /api/bookings` | `{ "roomId": "a-2-14", "start": "...", "end": "..." }` | `201` with the booking. `409 slot_taken` if taken, `400 bad_slot` if not on the 30 min grid, longer than 240 min, already over, more than 14 days ahead, or the room is not bookable |
| `DELETE /api/bookings/:id` | | Cancel before `start`. `200` with the booking in state `cancelled`. `409 already_started` if already active |
| `POST /api/bookings/:id/end` | | "I am leaving now". Ends the booking with `outcome: on_time`. `409 not_active` if the booking is not active. The room check starts later, when the room has been empty for 60 s |
| `POST /api/bookings/:id/extend` | | Moves `end` 30 min later. `200` with the booking. `409 slot_taken` if the next slot is taken, `409 not_active` if the booking is not active, `400 bad_slot` if the booking would get longer than 240 min |

A booking counts as active between `start` and `end` as long as it is `scheduled` or `active`. So `end` and `extend` also work for a booking that has started but has not been switched to `active` yet.

### Extending a booking

- The user can extend an active booking by 30 min at any time before it ends, with `POST /api/bookings/:id/extend`. It can be repeated until the booking is 240 min long.
- 5 min before the end of an active booking the backend offers the extension, if the next 30 min slot of the room is free and the device sees people (`people > 0`). It is offered at most once per booking:
  - a notification `extend_offer` to the booker, with `bookingId`. The web app shows a button on it that calls `/extend`;
  - a `display` command to the room device with the lines `Free after you` and `Extend +30 min?`.

Ids of bookings and notifications are integers. `requestId` of a room check stays a string.

| Error | When |
|---|---|
| `400 bad_slot` | See `POST /api/bookings` and `/extend` |
| `400 bad_range` | `from` and `to` of `GET /api/rooms/:id/bookings` are more than 14 days apart, or `to` is before `from` |
| `401 no_user` | The endpoint needs `X-User-Id` |
| `403 not_yours` | The booking belongs to another user |
| `404 not_found` | No booking with this id |
| `409 slot_taken` | The slot overlaps another booking of the same room |
| `409 already_started` | `DELETE` of a booking that is already active |
| `409 not_active` | `POST /api/bookings/:id/end` or `/extend` of a booking that is not active |

## 6. Notifications

```json
{
  "id": 7, "audience": "user", "type": "item_left", "roomId": "a-2-14", "bookingId": 42,
  "text": "Looks like a backpack was left in A 2.14", "imageUrl": "/api/notifications/7/image",
  "data": { "label": "backpack" }, "createdAt": "2026-11-28T17:01:30Z", "read": false
}
```

`imageUrl` is `null` when there is no image. `data` holds extra fields per type: `label` for `item_left`, `messScore`, `mess` and `unexplained` for the staff `mess`, `end` for `extend_offer`, `delta` (points taken) for `released` and `item_left` when the booking lost points.

| `type` | `audience` | When |
|---|---|---|
| `item_left` | `user` (the booker) | Room check found an item |
| `released` | `user` | The booking was released as a no-show. If the booking ended before anyone came and it was shorter than the 15 min no-show window (created in the middle of a slot), or the room device was offline, the text is "Your booking ended before you arrived." and no points are taken |
| `extend_offer` | `user` (the booker) | 5 min before the end, the next slot is free and people are in the room. Has `bookingId`, the web app shows an "Extend +30 min" button |
| `mess` | `user` (the booker) | The room may not have been tidied. Information only, **no effect on the reliability score** |
| `mess` | `staff` | The room may need cleaning. Comes with `messScore`, the list of found mess objects and `imageUrl` (the after photo with boxes drawn) |
| `baseline_failed` | `staff` | People were in the room when staff tried to set the clean baseline, nothing was changed |
| `baseline_missing` | `staff` | A room check was skipped because the room has no clean baseline yet |

| Endpoint | Result |
|---|---|
| `GET /api/notifications` | `{ "notifications": [ ... ] }`, newest first, at most 50. A user gets their own. Staff gets their own plus all `staff` ones. Polled every 5 s |
| `POST /api/notifications/:id/read` | Marks as read, returns the notification. `404 not_found` if it does not exist or is not visible to the caller |
| `GET /api/notifications/:id/image` | For `item_left`, a JPEG crop of the found item only, never the whole room. For staff `mess`, the after photo with boxes drawn. The booker's `mess` has no image. Needs `X-User-Id` like every other call. `404 no_image` if there is none |

## 7. Clean baseline for the mess check

Staff marks the room as clean. The backend sends `run_check` and keeps the photo as the baseline for this room (see [ROOM_CHECK.md](ROOM_CHECK.md)).

| Endpoint | Result |
|---|---|
| `POST /api/rooms/:id/baseline` | Only for staff (`403 staff_only`). `202` with `{ "requestId": "bas-..." }` while the photo is taken, then `GET /api/rooms/:id` shows the new `baselineAt`. `409 offline` if the device is offline. If the device sees people, the baseline is not changed and staff gets a `baseline_failed` notification |

## 7a. Reliability score

Soft and private, only the user sees their own score.

Every user starts with 100 points. Each finished booking changes the score once, by its `outcome`. The score never goes above 100 or below 0.

| `outcome` | Change |
|---|---|
| `on_time` | +2 |
| `left_early` | -5 |
| `overstay` | -5 |
| `no_show` | -15 |

A room check that ends in `error` or is `skipped` does not change the score. A `mess` notification does not change it either. The values are in `backend/app/config.py`.

The score comes in `GET /api/users` as `score`, the web app shows it next to the user switcher. `released` and `item_left` notifications say how many points were taken for that booking, if any, in the text and as `data.delta` (for example `-15`).

Planned: a reliability history endpoint with appeals. The history is already available as `GET /api/bookings?mine=true&past=true` with `outcome` and `scoreDelta`.

## 8. Demo users

`GET /api/users` returns the demo users for the switcher in the UI.

```json
{ "users": [ { "id": "u-anna", "name": "Anna", "role": "student", "score": 98 }, { "id": "u-staff", "name": "Facility staff", "role": "staff", "score": 100 } ] }
```

## 8a. Demo

| Endpoint | Result |
|---|---|
| `GET /api/health` | `{ "ok": true, "demoMode": true }`. The web app shows the reset button only when `demoMode` is true |
| `POST /api/demo/reset` | Only with `DEMO_MODE=true`, else `403 demo_only`. Deletes all bookings, room checks, notifications and score changes, sets every score back to 100. Clean baselines, rooms, users and telemetry stay. The device screens are sent again |

## 9. Room finder assistant

A person asks for a room in their own words, the assistant suggests 1-3 rooms. The model is any OpenAI-compatible chat API set in `.env`: `LLM_BASE_URL`, `LLM_MODEL`, `LLM_API_KEY`. Default is Groq (`https://api.groq.com/openai/v1`, `openai/gpt-oss-120b`). A local Ollama works through the same client (`http://ollama:11434/v1`, docker compose profile `local-llm`). The key stays on the backend.

`POST /api/assistant` with `{ "query": "quiet room for 4 at 15:00 for an hour" }` (1-500 characters). No `X-User-Id` needed.

```json
{
  "answer": "A 2.15 is free and quiet right now.",
  "rooms": [
    { "roomId": "a-2-15", "name": "A 2.15", "reason": "Free now, quiet, fits 4", "status": "free", "freeUntil": "2026-11-29T15:00:00Z" }
  ]
}
```

| Field | Meaning |
|---|---|
| `answer` | One or two short sentences from the model, in the language of the question |
| `rooms` | At most 3, best first. Only rooms that exist. Can be empty |
| `reason` | From the model, why the room fits |
| `name`, `status`, `freeUntil` | From the backend, never from the model. `status` for bookable rooms is `free`, `booked`, `in_use`, `checking` or `offline`, for open rooms `quiet`, `busy`, `full` or `offline`. `freeUntil` is set for a free bookable room that has a later booking today, `null` means free for the rest of the day |

The model gets the current time in Europe/Vienna and every room: id, name, type, capacity, status, `freeUntil`, free time today as ranges (`"09:00-12:30"`) for bookable rooms, `busy` and people count for open rooms, noise as a word, offline flag. The exact people count of bookable rooms is never sent. The reply is asked as a JSON object (`response_format`), providers without it are parsed the same way. The backend drops unknown room ids, keeps at most 3, and replaces `answer` if the model copied the example from the prompt.

| Error | When |
|---|---|
| `400 bad_request` | `query` missing, empty or longer than 500 characters |
| `502 assistant_bad_answer` | The model returned invalid JSON twice |
| `503 assistant_unavailable` | The provider is rate limited (429), did not answer within `ASSISTANT_TIMEOUT_S` (15 s), can not be reached, rejects the key or model, or `ASSISTANT_ENABLED=false` |

## 10. All error codes

Every error is `{ "error": { "code": "...", "message": "..." } }`.

| Status | `code` | When |
|---|---|---|
| 400 | `bad_request` | A missing or malformed field in the body, path or query |
| 400 | `bad_slot` | Booking not on the 30 min grid, longer than 240 min, over, more than 14 days ahead, or the room is not bookable |
| 400 | `bad_range` | `from` and `to` more than 14 days apart, or `to` before `from` |
| 401 | `no_user` | The endpoint needs `X-User-Id` |
| 401 | `unknown_user` | `X-User-Id` is not a known user |
| 403 | `not_yours` | The booking belongs to another user |
| 403 | `staff_only` | Only staff may do this |
| 403 | `demo_only` | `POST /api/demo/reset` without `DEMO_MODE=true` |
| 404 | `no_room` | No room with this id |
| 404 | `not_found` | No booking or notification with this id (or not visible to the caller) |
| 404 | `no_image` | The notification has no image |
| 409 | `slot_taken` | The slot overlaps another booking of the room |
| 409 | `already_started` | Cancel of a booking that has started |
| 409 | `not_active` | End or extend of a booking that is not running |
| 409 | `offline` | Baseline request while the device is offline |
| 502 | `assistant_bad_answer` | The model returned invalid JSON twice |
| 503 | `assistant_unavailable` | LLM provider busy, slow, unreachable or turned off |

## 11. Changing the API

1. Adding a field is fine. Removing or renaming one raises the version to v2.
2. Update this file in the same commit as the code.
