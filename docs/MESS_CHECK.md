# Room check: forgotten items and mess

How the backend finds out what was left in a room after a booking. Forgotten items and mess come from the same pipeline. It runs only local models, no external API, and compares the room with a stored baseline of the same room when it was clean.

## Goal

After a booking ends and the room is empty, answer three questions.

1. Was something forgotten (laptop, phone, backpack, keys, charger)?
2. Was the room left untidy (cups, papers, wrappers, bottles)?
3. Where exactly is it?

## Why local models and not a vision LLM

- **Privacy.** Photos never leave our server. A forgotten open laptop or papers on a desk stay with us.
- **Same input, same result.** A detector does not invent objects, so nobody gets a false notification because of a guess.
- **Boxes.** We need a box to cut out a forgotten item for its owner. Detectors give it directly.
- **Offline and reproducible.** No API key, the jury can run it.

## Baseline

The baseline is the "normal" state of a room. Everything in it, including a bag or a bottle that always stays there, is never reported as forgotten or as mess.

| Item | Rule |
|---|---|
| What is stored | Per room in the database: the baseline JPEG (about 40 KB, needed for the image difference step) and `BaselineResult`, the detections on it as JSON |
| When it is set | At installation, for every room, by staff |
| When it is updated | Only on purpose, when staff presses "update baseline" (furniture moved, new permanent equipment). Never automatically after cleaning, because anything the cleaner missed would become "normal" forever |
| Who computes it | The room check worker (see Runtime). It runs the models once on the new photo and overwrites the stored baseline. No comparison |
| Occupied room | If the device answers `run_check` with `status: "occupied"`, the baseline is not changed and staff sees "people in the room, try later" |

Both baseline and after photos are 640x480 JPEG from the same fixed camera. In Velxio the real detail is 320x240 (the emulator feeds the webcam at that size).

## Models

| Model | What it finds | Training |
|---|---|---|
| YOLO26m and YOLO26l (COCO) | Laptop, cell phone, backpack, handbag, umbrella, book, bottle, cup | None, ready weights |
| YOLOE-26 with text prompts | Classes we name at run time, see the list below | None, ready weights |

All three are in the Ultralytics package and run on CPU.

**Text prompts for YOLOE.**

| Group | Prompts |
|---|---|
| Items | `keys`, `wallet`, `phone charger`, `earbuds`, `student card`, `water bottle`, `jacket`, `glasses` |
| Mess | `paper cup`, `crumpled paper`, `food wrapper`, `paper sheets`, `plastic bag`, `food leftovers`, `can` |

The list is a starting point. We tune it on our test photos.

## Pipeline of one check

1. **Detect on the after photo only.** Run all three models. The baseline detections come from the database.
2. **Merge.** Put all boxes into one list. If two boxes from different models overlap strongly (IoU above 0.5) and are in the same group, keep the one with the higher score.
3. **Keep only new objects.** Drop every object that matches an object in the baseline at the same place (IoU above 0.5, same group). This applies to items and mess alike.
4. **Unexplained changes.** Compare the after photo with the baseline JPEG region by region (simple image difference after blur, no ML). Changed regions that no new object covers become "unexplained".
5. **Sort.**

| New object | Goes to |
|---|---|
| Item (laptop, phone, keys and so on) | `item_left` to the booker, with a crop of the item |
| Mess (cup, paper, wrapper and so on) | `mess` to the booker (soft) and to staff |
| Unexplained change on a desk or the floor | Only to staff, as "something was left on the desk" |

6. **Mess score.** Number of new mess objects plus the area of unexplained changes, scaled to 0-100. The room counts as untidy above a threshold we set on test photos.

A changed region alone never notifies the booker, only staff. So a moved chair or a shadow does not cause a false alarm for a student.

## Module interface (backend/app/vision)

```python
from app.vision import load_models, analyze_baseline, run_check

load_models() -> Models
analyze_baseline(models: Models, baseline_jpeg: bytes) -> BaselineResult
run_check(models: Models, baseline: BaselineResult, baseline_jpeg: bytes, after_jpeg: bytes) -> CheckResult
```

All three are synchronous. The module knows nothing about threads, queues, the database or MQTT.

`CheckResult` as JSON:

```json
{
  "items": [ { "label": "laptop", "score": 0.91, "box": [210, 180, 330, 260], "model": "yolo26l", "crop": "<base64 jpeg>" } ],
  "mess": [ { "label": "paper cup", "score": 0.74, "box": [402, 220, 430, 262], "model": "yoloe-26" } ],
  "unexplained": [ { "box": [120, 300, 180, 340], "area": 2400 } ],
  "messScore": 38,
  "untidy": true,
  "annotated": "<base64 jpeg of the after photo with boxes drawn>",
  "timingMs": 1100
}
```

`box` is `[x1, y1, x2, y2]` in pixels of the after photo.

## Runtime (backend)

- One dedicated background thread, started with the backend. It calls `load_models()` once and then waits on a queue.
- Two task types go into the same queue, so the models are only ever used by this thread.
  - `baseline(roomId, jpeg)` runs `analyze_baseline` and overwrites the stored baseline.
  - `check(roomId, requestId, jpeg)` loads the baseline of the room, runs `run_check`, stores the result and creates the notifications.
- The MQTT handler and `POST /api/rooms/:id/baseline` only put a task into the queue and return.
- The thread writes results to the database with its own session. The web app sees new notifications at its next 5 s poll.
- Why one thread. Ultralytics models must not be shared between threads, and on CPU one inference already uses all cores, so more threads would not make the queue faster. When many rooms are released at the same time (bookings end on :00 and :30), photos wait in the queue for a minute or two, which is fine because the check starts only after 60 s of an empty room anyway. With more cores or a GPU later, more workers with their own model copies can be added.

## Notifications

| Who | Notification | Effect |
|---|---|---|
| The booker | `item_left` with the crop of the item | None on the score |
| The booker | `mess`: "Looks like the room may not have been tidied after your booking" | Information only. **No change to the reliability score** |
| Staff | `mess`: "A 2.14 may need cleaning", with the list of mess objects, unexplained changes and the after photo with boxes drawn | Cleaning task. Closing it can optionally update the baseline |

The booker never gets the whole room photo, only crops of their items.

## Privacy

- Photos are taken only when the device sees nobody in the room (privacy rule in CONTRACT.md).
- All models run on our backend. No photo goes to an external service.
- The backend deletes the after photo once the check is done and the notifications are sent. The baseline is kept until staff replaces it.

## Demo

1. The webcam (Velxio) or a mock room points at a clean desk. Staff presses "set as clean" in the UI.
2. A booking starts and ends.
3. We put a laptop, keys, two paper cups and crumpled paper on the desk.
4. The booker gets `item_left` for the laptop and keys and the soft `mess` note. Staff gets `mess` with the boxes drawn on the photo.

The laptop with the webcam must not move between steps 1 and 4, otherwise objects shift and stop matching the baseline.

## Done when

- `python -m app.vision.cli baseline.jpg after.jpg` prints the `CheckResult` JSON and saves `annotated.jpg`.
- pytest on our photo pairs is right: clean vs clean (nothing), clean vs items, clean vs mess, clean vs moved chair (only unexplained, no booker notification).
- The full demo above runs end to end through the backend queue.

## Owner

Nazar (vision module), Yaroslav-K (queue thread, database, baseline endpoint, notifications).
