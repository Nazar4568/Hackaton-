# Room check

After a booking the backend finds out whether something was forgotten or the room was left untidy. It compares a fresh photo of the empty room with a clean photo of the same room. Only local models, no external API. Code: `backend/app/vision` (models), `backend/app/domain/checks.py` (queue, notifications).

## When it runs

A booking ended (`completed`), the room device is online and reports `people: 0` for 60 s (10 s in demo mode). The backend sends `run_check`, the device answers with a photo or `occupied`. Details and exceptions in [USER_FLOW.md](USER_FLOW.md#when-the-room-check-runs), messages in [CONTRACT.md](CONTRACT.md).

## Clean baseline

The baseline is the normal state of a room. Everything on it, including a bottle that always stands there, is never reported.

| Item | Rule |
|---|---|
| Stored | Per room in the database: the JPEG (for the image difference) and the detections on it as JSON |
| Set by | Staff, with **Set clean baseline** in the room panel. The device takes a photo, the worker runs the models once and overwrites the old baseline |
| Never automatic | Cleaning does not update it, or anything the cleaner missed would become "normal" forever |
| People in the room | The device answers `occupied`, the baseline stays, staff gets `baseline_failed` |
| No baseline | The check is skipped, staff gets `baseline_missing` |

Before a demo: fixed camera, empty and tidy table, the same light as later. A moved camera makes everything "new".

## Pipeline

```mermaid
flowchart TD
  A["After photo 640x480"] --> M1["YOLO26m (COCO)"]
  A --> M2["YOLO26l (COCO)"]
  A --> M3["YOLOE-26l + text prompts"]
  M1 & M2 & M3 --> MG["Merge boxes<br/>IoU > 0.5, items win over mess"]
  MG --> NEW["Keep only new objects<br/>no baseline box at IoU > 0.5"]
  BL[("Baseline detections")] --> NEW
  A --> DIFF["Image difference with baseline JPEG<br/>blur, threshold, morphology"]
  BJ[("Baseline JPEG")] --> DIFF
  NEW --> IT["items"]
  NEW --> MS["mess"]
  DIFF --> UN["unexplained<br/>changed regions not covered by a new object"]
  MS & UN --> SC["messScore 0-100, untidy at >= 50"]
```

1. **Detect** on the after photo with all three models (640 px, COCO confidence 0.35, YOLOE 0.25). The baseline detections come from the database.
2. **Merge** across models and groups: if two boxes overlap with IoU above 0.5, one stays. An item wins over mess (a bottle seen as COCO `bottle` and as YOLOE `water bottle` is one item), then the higher score.
3. **Keep only new objects:** drop every object that has a baseline box at the same place (IoU above 0.5), whatever its group.
4. **Unexplained changes:** blurred absolute difference with the baseline JPEG, threshold, morphology. Regions of at least 1200 px² that no new object covers are "unexplained". Always on, there is no switch for it.
5. **Score:** `messScore = 25 × new mess objects + 1200 × (unexplained area / image area)`, capped at 100. **Untidy at 50**, that is two mess objects or one plus a large change.

| Group | COCO classes | YOLOE text prompts |
|---|---|---|
| Items | laptop, cell phone, backpack, handbag, umbrella, book | keys, wallet, phone charger, earbuds, student card, water bottle, jacket, glasses |
| Mess | bottle, cup | paper cup, crumpled paper, food wrapper, paper sheets, plastic bag, food leftovers, can |

All values are in `backend/app/vision/config.py`.

## Who is notified

| Finding | Notification | To | Image |
|---|---|---|---|
| New item | `item_left`: "Looks like a laptop was left in A 2.14." | The booker only | Crop of the item |
| Untidy and at least one mess object | `mess`: "may not have been tidied" | The booker | None. No score change |
| Untidy, or any unexplained change | `mess`: "A 2.14 may need cleaning", with `messScore`, the mess list and the number of unexplained changes | Staff | The after photo with boxes drawn |

A changed region alone never reaches the student, only staff, so a moved chair or a shadow does not cause a false alarm for them. One mess object without other changes (score 25) notifies nobody.

## Runtime

- **One worker thread with a queue.** It loads the models once at start and then takes tasks one by one: a baseline photo or a check photo. Ultralytics models must not be shared between threads, and one inference already uses all CPU cores, so more threads would not be faster.
- The MQTT handler only decodes the photo and puts it into the queue.
- **About 1-3 s per check** on a laptop CPU (measured 1.1-2.4 s). Bookings end on :00 and :30, so several checks can queue up. That is fine, they start only after 60 s of an empty room anyway.
- **The after photo is not stored.** The check result is stored without images. The item crops live in the booker's notification, the annotated photo in the staff notification.

## Limits

- The board camera in Velxio gets 320x240 webcam frames, upscaled to 640x480. Small items (keys, earbuds) are hard to see. mock-devices send real 640x480 photos.
- A detector can miss objects or see a "bottle" that is not there. The threshold of two mess objects keeps single false hits away from students.
- Planned: projector left on (bright screen plus the `hum` the device already sends), lights left on (`brightness`).
