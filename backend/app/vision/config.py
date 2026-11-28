"""Configuration for the room check vision module."""

import os
from pathlib import Path

# Weights live in backend/weights/ locally (/app/weights in Docker), gitignored,
# and are downloaded on first load_models(). Override with VISION_WEIGHTS_DIR if needed.
WEIGHTS_DIR: Path = Path(
    os.environ.get("VISION_WEIGHTS_DIR")
    or Path(__file__).resolve().parents[2] / "weights"
)

# Ultralytics checkpoints (for text prompts, YOLOE-26 requires the *-seg.pt checkpoint)
YOLO26M_WEIGHTS = "yolo26m.pt"
YOLO26L_WEIGHTS = "yolo26l.pt"
YOLOE26_WEIGHTS = "yoloe-26l-seg.pt"  # Switch to "yoloe-26m-seg.pt" for faster CPU runtime

# Inference settings
INFERENCE_IMGSZ = 640
COCO_CONF_THRESHOLD = 0.35
YOLOE_CONF_THRESHOLD = 0.25

# COCO class groups
COCO_ITEM_CLASSES: tuple[str, ...] = (
    "laptop",
    "cell phone",
    "backpack",
    "handbag",
    "umbrella",
    "book",
)

COCO_MESS_CLASSES: tuple[str, ...] = (
    "bottle",
    "cup",
)

# YOLOE open-vocabulary prompts
YOLOE_ITEM_PROMPTS: tuple[str, ...] = (
    "keys",
    "wallet",
    "phone charger",
    "earbuds",
    "student card",
    "water bottle",
    "jacket",
    "glasses",
)

YOLOE_MESS_PROMPTS: tuple[str, ...] = (
    "paper cup",
    "crumpled paper",
    "food wrapper",
    "paper sheets",
    "plastic bag",
    "food leftovers",
    "can",
)

# Merging and baseline comparison thresholds
MERGE_IOU_THRESHOLD = 0.50
BASELINE_MATCH_IOU_THRESHOLD = 0.50

# Non-ML image diff (unexplained changes)
DIFF_BLUR_KERNEL = 21              # Must be odd
DIFF_PIXEL_THRESHOLD = 30          # Per-channel absolute difference threshold (0-255)
DIFF_MORPH_OPEN_KERNEL = 5         # Removes sensor noise
DIFF_MORPH_CLOSE_KERNEL = 19       # Connects nearby blobs of the same moved object
MIN_UNEXPLAINED_AREA = 1200        # Minimum bounding box area in pixels to keep
UNEXPLAINED_COVER_RATIO = 0.40     # Drop region if >= 40% is covered by a detected new object
UNEXPLAINED_COVER_IOU = 0.30       # Or if IoU with a detected new object >= 0.30

# Mess scoring (0-100)
MESS_OBJECT_WEIGHT = 25.0          # Points per new mess object
UNEXPLAINED_AREA_SCALE = 1200.0    # Scales (total_unexplained_area / image_area) into points
UNTIDY_SCORE_THRESHOLD = 50        # Room counts as untidy at messScore >= 50 (two mess objects)

# Output JPEG encoding
CROP_PADDING_PX = 8
JPEG_QUALITY = 85
