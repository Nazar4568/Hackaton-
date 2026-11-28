"""Baseline analysis and room-check pipeline: validation, inference, diffing, crops, annotation."""

import base64
import time

import cv2
import numpy as np

from app.vision import config
from app.vision.diff import (
    compute_mess_score,
    filter_new_detections,
    find_unexplained_changes,
    merge_detections,
    scale_baseline_detections,
)
from app.vision.models import Models, detect_all
from app.vision.schemas import (
    BaselineDetection,
    BaselineResult,
    CheckResult,
    ItemDetection,
    MessDetection,
    UnexplainedRegion,
)

# BGR colors for annotation
_COLOR_ITEM = (255, 160, 0)        # Blue-cyan for forgotten items
_COLOR_MESS = (40, 40, 235)        # Red for mess
_COLOR_UNEXPLAINED = (0, 200, 255) # Amber for unexplained changes


def decode_jpeg(data: bytes, name: str = "image") -> np.ndarray:
    """Strictly validate JPEG bytes and decode them to a BGR numpy array."""
    if not isinstance(data, (bytes, bytearray)) or len(data) < 4:
        raise ValueError(f"{name} is empty or not valid JPEG bytes")

    # Reject PNG/WebP/arbitrary files that cv2.imdecode would otherwise accept
    if bytes(data[:3]) != b"\xff\xd8\xff":
        raise ValueError(f"{name} does not have a valid JPEG header")

    arr = np.frombuffer(data, dtype=np.uint8)
    image = cv2.imdecode(arr, cv2.IMREAD_COLOR)
    if image is None or image.size == 0:
        raise ValueError(f"{name} could not be decoded as a valid JPEG")
    return image


def _encode_jpeg_b64(image_bgr: np.ndarray, quality: int = config.JPEG_QUALITY) -> str:
    ok, encoded = cv2.imencode(".jpg", image_bgr, [cv2.IMWRITE_JPEG_QUALITY, quality])
    if not ok:
        raise RuntimeError("Failed to encode image as JPEG")
    return base64.b64encode(encoded.tobytes()).decode("ascii")


def _crop_item_b64(image_bgr: np.ndarray, box: tuple[int, int, int, int]) -> str:
    height, width = image_bgr.shape[:2]
    pad = config.CROP_PADDING_PX
    x1 = max(0, box[0] - pad)
    y1 = max(0, box[1] - pad)
    x2 = min(width, box[2] + pad)
    y2 = min(height, box[3] + pad)
    crop = image_bgr[y1:y2, x1:x2]
    return _encode_jpeg_b64(crop)


def _draw_label(
    canvas: np.ndarray,
    box: list[int],
    text: str,
    color: tuple[int, int, int],
) -> None:
    x1, y1, x2, y2 = box
    cv2.rectangle(canvas, (x1, y1), (x2, y2), color, 2)

    font = cv2.FONT_HERSHEY_SIMPLEX
    scale = 0.50
    thickness = 1
    (tw, th), _ = cv2.getTextSize(text, font, scale, thickness)
    text_y = max(y1 - 4, th + 6)

    cv2.rectangle(canvas, (x1, text_y - th - 6), (x1 + tw + 6, text_y + 2), color, -1)
    cv2.putText(
        canvas,
        text,
        (x1 + 3, text_y - 2),
        font,
        scale,
        (0, 0, 0),
        thickness,
        cv2.LINE_AA,
    )


def _annotate_after(
    after_bgr: np.ndarray,
    items: list[ItemDetection],
    mess: list[MessDetection],
    unexplained: list[UnexplainedRegion],
) -> str:
    canvas = after_bgr.copy()
    for region in unexplained:
        _draw_label(canvas, region.box, f"unexplained ({region.area}px)", _COLOR_UNEXPLAINED)
    for det in mess:
        _draw_label(canvas, det.box, f"mess: {det.label} {det.score:.2f}", _COLOR_MESS)
    for det in items:
        _draw_label(canvas, det.box, f"item: {det.label} {det.score:.2f}", _COLOR_ITEM)
    return _encode_jpeg_b64(canvas)


def analyze_baseline(models: Models, baseline_jpeg: bytes) -> BaselineResult:
    """Run all three detectors on a clean baseline JPEG and return serializable detections."""
    baseline_bgr = decode_jpeg(baseline_jpeg, name="baseline_jpeg")
    height, width = baseline_bgr.shape[:2]

    raw_detections = detect_all(models, baseline_bgr)
    merged = merge_detections(raw_detections)

    return BaselineResult(
        width=width,
        height=height,
        detections=[
            BaselineDetection(
                label=det.label,
                group=det.group,
                score=det.score,
                box=list(det.box),
                model=det.model,
            )
            for det in merged
        ],
    )


def run_check(
    models: Models,
    baseline: BaselineResult,
    baseline_jpeg: bytes,
    after_jpeg: bytes,
) -> CheckResult:
    """Detect objects on the after photo only and compare against the stored baseline."""
    t0 = time.perf_counter()

    baseline_bgr = decode_jpeg(baseline_jpeg, name="baseline_jpeg")
    after_bgr = decode_jpeg(after_jpeg, name="after_jpeg")

    # Align baseline JPEG and boxes to the after photo dimensions so all boxes are in after pixels
    after_h, after_w = after_bgr.shape[:2]
    if baseline_bgr.shape[:2] != (after_h, after_w):
        baseline_bgr = cv2.resize(
            baseline_bgr, (after_w, after_h), interpolation=cv2.INTER_AREA
        )

    after_raw = detect_all(models, after_bgr)
    after_merged = merge_detections(after_raw)
    baseline_dets = scale_baseline_detections(baseline, after_w, after_h)

    new_detections = filter_new_detections(after_merged, baseline_dets)
    unexplained = find_unexplained_changes(baseline_bgr, after_bgr, new_detections)

    items: list[ItemDetection] = []
    mess: list[MessDetection] = []

    for det in new_detections:
        box_list = list(det.box)
        if det.group == "items":
            items.append(
                ItemDetection(
                    label=det.label,
                    score=det.score,
                    box=box_list,
                    model=det.model,
                    crop=_crop_item_b64(after_bgr, det.box),
                )
            )
        else:
            mess.append(
                MessDetection(
                    label=det.label,
                    score=det.score,
                    box=box_list,
                    model=det.model,
                )
            )

    mess_score, untidy = compute_mess_score(len(mess), unexplained, (after_h, after_w))
    annotated_b64 = _annotate_after(after_bgr, items, mess, unexplained)
    timing_ms = int(round((time.perf_counter() - t0) * 1000))

    return CheckResult(
        items=items,
        mess=mess,
        unexplained=unexplained,
        messScore=mess_score,
        untidy=untidy,
        annotated=annotated_b64,
        timingMs=timing_ms,
    )
