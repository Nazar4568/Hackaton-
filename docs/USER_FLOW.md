# User flow

## Roles

| Role | Can |
|---|---|
| Student | See the map, ask the assistant, book, extend, leave, cancel, get notifications, see their own score and history |
| Staff | See the map, get mess and baseline notifications, open Needs attention, set the clean baseline of a room |

The demo has no login. The user is picked in the header menu (Anna, Ben, Facility staff) or with `?user=u-anna` in the URL.

## Room types and states on the map

| Bookable room | Meaning |
|---|---|
| Free (green) | No booking now |
| Booked (yellow) | A booking is running, nobody in the room yet |
| In use (coral) | A booking is running and the device sees people |
| Checking (purple, pulsing) | A booking ended, the room check is waiting for an empty room or running |
| Offline (grey, dashed) | No message from the device for 30 s, or it sent `offline` |

Bookable rooms never show how many people are inside.

| Open room | Meaning |
|---|---|
| Quiet / Busy / Full (three shades of teal) | Share of capacity used: up to 1/3, up to 2/3, more. The panel shows the people count and noise as a word (quiet, normal, loud) |

Open rooms have no booking: anyone can walk in. Rooms without a device (stairs, WC, labs) are drawn grey without a state.

## Student

### Find a room

1. Open the map, switch floors, tap a room. The side panel shows its state, noise and, for bookable rooms, today's free slots.
2. Or ask the assistant above the map: "Quiet room for 4 at 15:00 for an hour". It suggests up to 3 rooms with a reason. Each has **Show on map** and **Book**. "← Back to results" returns to the list.

### Book and use

1. Pick a day (today, tomorrow, a date up to 14 days ahead), a free start slot and a duration (30-120 min, up to 4 hours in total).
2. The booking appears in **My bookings** and as a strip under the header while it runs.
3. **Check-in is automatic:** the first telemetry with `people > 0` during the booking checks it in.
4. Not there within 15 minutes: the booking is released (no-show, -15) and the slot is free again.
5. **Extend +30** while the booking runs, if the next 30 minutes are free. Five minutes before the end the app offers this by itself (the offer is also sent as device screen text).
6. **I'm leaving** ends the booking now as on time. The room check runs once the room is empty.
7. Left without pressing it: after 10 minutes of an empty room the booking ends as left early (-5). A shorter break changes nothing.
8. Still inside after the end: once they leave, or when the next booking starts, the outcome becomes overstay (-5) if it took more than 2 minutes.
9. **Cancel** a booking any time before it starts, no points.

### After the booking

1. The strip shows "checking the room…", then the result: "All good, +2" or "You left a laptop, see notifications".
2. A forgotten item comes as a notification with a crop of the item. Only the booker gets it.
3. **Profile** shows the score ring, the rules and the history of finished bookings with their points.

## Staff

1. **Needs attention** lists open mess and baseline notifications: room, mess score, what was found, the annotated photo. **Done** marks one as handled.
2. **Set clean baseline** in the room panel: the room must be empty and tidy. The device takes a photo, the backend keeps it as the reference for later checks.
3. **Baseline failed:** people were in the room, the baseline was not changed. Try again later.
4. **Baseline missing:** a room check was skipped because the room has no baseline yet. Set one.

## Booking state machine

```mermaid
stateDiagram-v2
  [*] --> scheduled: booked for later
  [*] --> active: booked for the running slot
  scheduled --> cancelled: Cancel before start
  scheduled --> active: start time
  active --> active: check-in (people > 0), Extend +30
  active --> no_show: nobody within 15 min, or nobody until the end
  active --> completed: I'm leaving (on_time)
  active --> completed: room empty 10 min after check-in (left_early)
  active --> completed: end time (on_time, or overstay later)
  completed --> [*]: room check
  no_show --> [*]: no room check
  cancelled --> [*]
```

| Outcome | When | Points |
|---|---|---|
| `on_time` | Left by the end, or pressed I'm leaving | +2 |
| `left_early` | Checked in, then the room was empty for 10 min before the end | -5 |
| `overstay` | Still inside more than 2 min after the end (decided when they leave or the next booking starts) | -5 |
| `no_show` | No check-in within 15 min of the start (or of booking, if booked late) | -15 |

No points for a no-show when the device was offline (we cannot tell) or when the booking was shorter than the 15-minute window.

### When the room check runs

| After | Room check |
|---|---|
| `completed` (any outcome) | Yes, once the room was empty for 60 s. `occupied` answers are retried |
| Next booking already started and people are inside | Skipped (`checkStatus: skipped`) |
| `no_show`, `cancelled` | No, nobody was there |
| Device does not answer 3 times | `checkStatus: error`, no points change |

Details of the check: [ROOM_CHECK.md](ROOM_CHECK.md).

## Timers

All in `backend/app/config.py`, each can be set in `.env`. `DEMO_MODE=true` replaces the first five with demo values, unless they are set explicitly.

| What | Normal | Demo | `.env` |
|---|---|---|---|
| Room empty before the room check | 60 s | 10 s | `EMPTY_AFTER_S` |
| Empty room during a booking counts as left early after | 10 min | 1 min | `AWAY_AFTER_S` |
| No check-in, released as no-show after | 15 min | 2 min | `NO_SHOW_AFTER_S` |
| Extension offered before the end | 5 min | 1 min | `EXTEND_OFFER_BEFORE_S` |
| Grace time before overstay | 2 min | 20 s | `OVERSTAY_GRACE_S` |
| Device answer to `run_check` | 30 s, 3 tries | same | `CHECK_TIMEOUT_S`, `CHECK_MAX_ATTEMPTS` |
| Device counts as offline after | 30 s | same | `ONLINE_TIMEOUT_S` |
| Lifecycle loop | 5 s | same | `LIFECYCLE_TICK_S` |
| Slot grid, longest booking, days ahead | 30 min, 240 min, 14 days | same | `SLOT_MINUTES`, `BOOKING_MAX_MINUTES`, `BOOKING_HORIZON_DAYS` |
| One extension | 30 min | same | `EXTEND_MINUTES` |

## Reliability score

- Everyone starts at 100. The score stays between 0 and 100.
- Each finished booking changes it once: on time +2, left early -5, overstay -5, no-show -15.
- Room check results, mess notifications, cancellations and checks that failed never change it.
- Only the user sees their own score (profile and header).
- Values in `.env`: `SCORE_ON_TIME`, `SCORE_LEFT_EARLY`, `SCORE_OVERSTAY`, `SCORE_NO_SHOW`.
- Planned: appeals, a lower limit of parallel bookings after repeated no-shows.
