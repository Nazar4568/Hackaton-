# Vision Module (`app.vision`)

Local CPU room-check pipeline for Smart Campus Room Assistant.

## Installation

From `backend/`:

```bash
# On Linux, install CPU-only PyTorch first to avoid pulling multi-GB CUDA wheels:
pip install --index-url https://download.pytorch.org/whl/cpu torch torchvision

pip install -e ".[dev,vision]"
```

The backend can also run without the `vision` extra when `VISION_ENABLED=false`.

> On the first `load_models()` call, Ultralytics downloads `yolo26m.pt`, `yolo26l.pt`, `yoloe-26l-seg.pt`, and `mobileclip2_b.ts` into `backend/weights/` (gitignored). Run once with internet access before offline demos.

## Public API

```python
from app.vision import BaselineResult, CheckResult, Models, analyze_baseline, load_models, run_check

models: Models = load_models()
baseline: BaselineResult = analyze_baseline(models, baseline_jpeg_bytes)

# BaselineResult serializes to JSON for database storage:
baseline_json = baseline.model_dump_json()
restored_baseline = BaselineResult.model_validate_json(baseline_json)

result: CheckResult = run_check(models, restored_baseline, baseline_jpeg_bytes, after_jpeg_bytes)
```

## Quick CLI Check (run from `backend/`)

```bash
python -m app.vision.cli tests/vision/fixtures/clean_1.jpg tests/vision/fixtures/items.jpg
```

## Running Tests (run from `backend/`)

Place 640x480 JPEG fixture photos in `backend/tests/vision/fixtures/`:
- `clean_1.jpg`
- `clean_2.jpg`
- `items.jpg`
- `mess.jpg`
- `moved_chair.jpg`

Then run:

```bash
python -m pytest tests/vision/test_vision.py -v
```
