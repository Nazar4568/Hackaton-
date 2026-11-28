"""Box geometry, cross-model merging, baseline diffing, and non-ML change detection."""

import cv2
import numpy as np

from app.vision import config
from app.vision.models import RawDetection
from app.vision.schemas import BaselineResult, UnexplainedRegion


def compute_iou(box_a: tuple[int, int, int, int], box_b: tuple[int, int, int, int]) -> float:
    """Compute Intersection over Union for two [x1, y1, x2, y2] boxes."""
    ix1 = max(box_a[0], box_b[0])
    iy1 = max(box_a[1], box_b[1])
    ix2 = min(box_a[2], box_b[2])
    iy2 = min(box_a[3], box_b[3])

    inter_w = max(0, ix2 - ix1)
    inter_h = max(0, iy2 - iy1)
    inter_area = inter_w * inter_h
    if inter_area == 0:
        return 0.0

    area_a = max(0, box_a[2] - box_a[0]) * max(0, box_a[3] - box_a[1])
    area_b = max(0, box_b[2] - box_b[0]) * max(0, box_b[3] - box_b[1])
    union = area_a + area_b - inter_area
    return float(inter_area / union) if union > 0 else 0.0


def compute_coverage(
    region_box: tuple[int, int, int, int],
    cover_box: tuple[int, int, int, int],
) -> float:
    """Fraction of region_box area overlapped by cover_box."""
    ix1 = max(region_box[0], cover_box[0])
    iy1 = max(region_box[1], cover_box[1])
    ix2 = min(region_box[2], cover_box[2])
    iy2 = min(region_box[3], cover_box[3])

    inter_area = max(0, ix2 - ix1) * max(0, iy2 - iy1)
    region_area = max(0, region_box[2] - region_box[0]) * max(0, region_box[3] - region_box[1])
    return float(inter_area / region_area) if region_area > 0 else 0.0


def merge_detections(
    detections: list[RawDetection],
    iou_threshold: float = config.MERGE_IOU_THRESHOLD,
) -> list[RawDetection]:
    """Merge overlapping detections across models and groups.

    Items take precedence over mess when boxes overlap strongly (for example,
    COCO ``bottle`` vs YOLOE ``water bottle``). Within the same group, the
    higher confidence score wins.
    """
    ordered = sorted(
        detections,
        key=lambda d: (0 if d.group == "items" else 1, -d.score),
    )
    kept: list[RawDetection] = []

    for candidate in ordered:
        is_duplicate = any(
            compute_iou(existing.box, candidate.box) > iou_threshold
            for existing in kept
        )
        if not is_duplicate:
            kept.append(candidate)

    return kept


def scale_baseline_detections(
    baseline: BaselineResult,
    target_width: int,
    target_height: int,
) -> list[RawDetection]:
    """Convert stored BaselineResult detections into target image pixel coordinates."""
    sx = target_width / baseline.width
    sy = target_height / baseline.height
    scaled: list[RawDetection] = []

    for det in baseline.detections:
        x1 = max(0, min(target_width - 1, int(round(det.box[0] * sx))))
        y1 = max(0, min(target_height - 1, int(round(det.box[1] * sy))))
        x2 = max(0, min(target_width, int(round(det.box[2] * sx))))
        y2 = max(0, min(target_height, int(round(det.box[3] * sy))))
        if x2 <= x1 or y2 <= y1:
            continue
        scaled.append(
            RawDetection(
                label=det.label,
                group=det.group,
                score=det.score,
                box=(x1, y1, x2, y2),
                model=det.model,
            )
        )
    return scaled


def filter_new_detections(
    after_detections: list[RawDetection],
    baseline_detections: list[RawDetection],
    iou_threshold: float = config.BASELINE_MATCH_IOU_THRESHOLD,
) -> list[RawDetection]:
    """Keep only detections from the after photo that have no matching object in baseline.

    Matching ignores the group so an object already present in the baseline is
    never reported as new even if a different model or group detects it later.
    """
    new_objects: list[RawDetection] = []
    for det in after_detections:
        matched_in_baseline = any(
            compute_iou(det.box, base.box) > iou_threshold
            for base in baseline_detections
        )
        if not matched_in_baseline:
            new_objects.append(det)
    return new_objects


def find_unexplained_changes(
    baseline_bgr: np.ndarray,
    after_bgr: np.ndarray,
    new_detections: list[RawDetection],
) -> list[UnexplainedRegion]:
    """Detect changed regions via blurred image diff that are not covered by any new object."""
    k = config.DIFF_BLUR_KERNEL | 1
    blur_base = cv2.GaussianBlur(baseline_bgr, (k, k), 0)
    blur_after = cv2.GaussianBlur(after_bgr, (k, k), 0)

    # Max per-channel diff catches both brightness and color changes
    diff_bgr = cv2.absdiff(blur_after, blur_base)
    diff_max = np.max(diff_bgr, axis=2)

    _, binary = cv2.threshold(
        diff_max, config.DIFF_PIXEL_THRESHOLD, 255, cv2.THRESH_BINARY
    )

    open_kernel = cv2.getStructuringElement(
        cv2.MORPH_ELLIPSE, (config.DIFF_MORPH_OPEN_KERNEL, config.DIFF_MORPH_OPEN_KERNEL)
    )
    close_kernel = cv2.getStructuringElement(
        cv2.MORPH_ELLIPSE, (config.DIFF_MORPH_CLOSE_KERNEL, config.DIFF_MORPH_CLOSE_KERNEL)
    )
    cleaned = cv2.morphologyEx(binary, cv2.MORPH_OPEN, open_kernel)
    cleaned = cv2.morphologyEx(cleaned, cv2.MORPH_CLOSE, close_kernel)

    contours, _ = cv2.findContours(cleaned, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    regions: list[UnexplainedRegion] = []

    for contour in contours:
        x, y, w, h = cv2.boundingRect(contour)
        area = int(w * h)
        if area < config.MIN_UNEXPLAINED_AREA:
            continue

        region_box = (x, y, x + w, y + h)
        covered = any(
            compute_coverage(region_box, det.box) >= config.UNEXPLAINED_COVER_RATIO
            or compute_iou(region_box, det.box) >= config.UNEXPLAINED_COVER_IOU
            for det in new_detections
        )
        if not covered:
            regions.append(UnexplainedRegion(box=[x, y, x + w, y + h], area=area))

    regions.sort(key=lambda r: r.area, reverse=True)
    return regions


def compute_mess_score(
    mess_count: int,
    unexplained: list[UnexplainedRegion],
    image_shape: tuple[int, int],
) -> tuple[int, bool]:
    """Scale new mess count and unexplained change area into a 0-100 score and untidy flag."""
    height, width = image_shape
    total_pixels = max(1, height * width)
    unexplained_area = sum(region.area for region in unexplained)

    raw_score = (
        mess_count * config.MESS_OBJECT_WEIGHT
        + (unexplained_area / total_pixels) * config.UNEXPLAINED_AREA_SCALE
    )
    score = int(max(0, min(100, round(raw_score))))
    untidy = score >= config.UNTIDY_SCORE_THRESHOLD
    return score, untidy
