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

> On the first `load_models()` call, Ultralytics downloads `yolo26m.pt`, `yolo26l.pt`, `yoloe-26l-seg.pt`, and `mobileclip2_b.ts` (~400 MB total) into `backend/weights/` locally or `/app/weights` inside Docker (override with `VISION_WEIGHTS_DIR`). `backend/weights/` is gitignored.

## Weights & Docker

Weights are kept out of the Docker image and mounted via a volume so code rebuilds stay fast and weights persist across container restarts:

1. **Build the image with vision support** (`backend/Dockerfile` installs `git` for `clip` and uses the CPU-only PyTorch index):
   ```bash
   docker build --build-arg INSTALL_VISION=true -f backend/Dockerfile -t campus-backend .
   ```

2. **Pre-download weights before an offline demo** (choose either option):
   - **Host bind mount (simplest):** download once into `backend/weights/`, then mount it into the container:
     ```bash
     # From backend/ (or via docker run below)
     python -c "from app.vision import load_models; load_models()"

     # Mount pre-downloaded weights into Docker (from repo root)
     docker run -p 8000:8000 -v "$(pwd)/backend/weights:/app/weights" campus-backend
     ```
   - **Named Docker volume:** pre-warm the volume once with internet access, then reuse it offline:
     ```bash
     docker run --rm -v vision-weights:/app/weights campus-backend \
       python -c "from app.vision import load_models; load_models()"

     docker run -p 8000:8000 -v vision-weights:/app/weights campus-backend
     ```
   If the mounted directory is empty and the container has internet access, the vision worker automatically downloads the weights into `/app/weights` on first startup and caches them in the volume.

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
