# Models

| Task | Where | Model | Trained by us |
|---|---|---|---|
| People count | Device | ESP-DL `pedestrian_detect` (Pico S8 v1) | No |
| Noise level | Device | RMS of the microphone signal, no ML | No |
| Forgotten items and mess | Backend | YOLO26m, YOLO26l, YOLOE-26l with text prompts | No |
| Room finder | External API | `openai/gpt-oss-120b` on Groq (or any OpenAI-compatible model) | No |

We train nothing. Ready models and simple signal processing solve each task, and every trained model would be a risk on demo day.

## People count on the device

| Item | Value |
|---|---|
| Model | Espressif `pedestrian_detect`, Pico S8 v1, INT8, embedded in the firmware |
| Input | 224x224 RGB, the centre crop of the 640x480 camera frame |
| Output | Boxes after a score threshold of 0.7 and NMS 0.5. The count of boxes is `people` |
| Velxio build | The emulator crashes on the optimised S3 SIMD kernels, so the firmware is built with portable scalar kernels (`VELXIO_SCALAR=ON`). A real board uses the native kernels |
| Speed in Velxio | About 4.7 s per frame (scalar) |
| Accuracy check | 3 people found on the reference photo, outputs equal to the CPU reference bit for bit |
| Limits | Meant for standing or walking people. The centre crop sees only the middle of the frame |

Details in [FIRMWARE.md](FIRMWARE.md).

**Noise:** RMS of the I2S microphone once per second, turned into a relative dB value (not calibrated, good for comparing rooms). The backend turns it into a word: quiet below 40, loud from 55.

## Room check on the backend

| Model | Finds | Weights |
|---|---|---|
| YOLO26m (COCO) | laptop, cell phone, backpack, handbag, umbrella, book, bottle, cup | `yolo26m.pt` |
| YOLO26l (COCO) | same classes, a second opinion | `yolo26l.pt` |
| YOLOE-26l with text prompts | keys, wallet, phone charger, earbuds, student card, water bottle, jacket, glasses; paper cup, crumpled paper, food wrapper, paper sheets, plastic bag, food leftovers, can | `yoloe-26l-seg.pt` plus the text encoder `mobileclip2_b.ts` |

- All from the Ultralytics package, CPU only (PyTorch CPU build in Docker).
- **Weights** (about 400 MB, `mobileclip2_b.ts` alone 242 MB) are downloaded by Ultralytics on the first start into the Docker volume `vision-weights` (`/app/weights`). The backend runs from that folder, so every download lands in the volume and survives container re-creation.
- Load once at start, then about 1-3 s per check.
- How they are combined: [ROOM_CHECK.md](ROOM_CHECK.md).

## Room finder (LLM)

| Item | Value |
|---|---|
| Provider | Any OpenAI-compatible chat API. Default Groq, `LLM_BASE_URL=https://api.groq.com/openai/v1` |
| Model | `openai/gpt-oss-120b` (`LLM_MODEL`). Local option: `qwen2.5:3b` in Ollama with `--profile local-llm` |
| Settings | Temperature 0, JSON object reply, timeout 15 s |
| System prompt | `backend/app/assistant/prompt.py`: the two room types and their rules (30 min slots, check-in), what each status means, rules (only rooms from the list, the whole requested time must be free, capacity at least the group size, smallest room that fits, quiet requests prefer quiet and bookable rooms, nothing fits: say what is closest, off-topic: say it only finds rooms, answer in the language of the question), and the JSON reply format with an example |
| Context | Time in Europe/Vienna and every room: type, capacity, status, `freeUntil`, free ranges today, busy level and people for open rooms, noise word, offline flag. No people count for bookable rooms |
| Validation | Unknown room ids are dropped, at most 3 rooms, name, status and `freeUntil` come from the backend. Invalid JSON: one retry, then `502`. A copied prompt example is replaced |

Measured on the same room state: 5 test questions ("quiet room for 4 now", "where can I sit right now?", "room for 6 at 15:00 for 1 hour", "room for 20 people now", "what is the weather?"), all correct, 0.6-1.8 s each. The local `qwen2.5:3b` on CPU took 6-60 s and got 3 of 5 wrong, see [DECISIONS.md](DECISIONS.md#16-assistant-through-an-openai-compatible-api-groq-not-a-local-model-by-default).
