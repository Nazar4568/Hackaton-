"""Unit and fixture-based integration tests for app.vision."""

from pathlib import Path
import os
import sys
import types

import pytest

cv2 = pytest.importorskip("cv2")
np = pytest.importorskip("numpy")

from app.vision import (
    BaselineResult,
    CheckResult,
    Models,
    analyze_baseline,
    load_models,
    run_check,
)
from app.vision.diff import (
    compute_iou,
    compute_mess_score,
    filter_new_detections,
    find_unexplained_changes,
    merge_detections,
    scale_baseline_detections,
)
from app.vision.models import RawDetection
from app.vision.pipeline import decode_jpeg
from app.vision.schemas import BaselineDetection

FIXTURES_DIR = Path(__file__).parent / "fixtures"


def _make_jpeg(image_bgr: np.ndarray) -> bytes:
    ok, buf = cv2.imencode(".jpg", image_bgr, [cv2.IMWRITE_JPEG_QUALITY, 70])
    assert ok
    return buf.tobytes()


# --- Fast unit tests (no model weights required) ---


def test_decode_jpeg_rejects_invalid_bytes() -> None:
    with pytest.raises(ValueError):
        decode_jpeg(b"not a jpeg at all")


def test_decode_jpeg_rejects_png() -> None:
    img = np.zeros((100, 100, 3), dtype=np.uint8)
    ok, png_buf = cv2.imencode(".png", img)
    assert ok
    with pytest.raises(ValueError):
        decode_jpeg(png_buf.tobytes())


def test_baseline_result_json_roundtrip() -> None:
    baseline = BaselineResult(
        width=640,
        height=480,
        detections=[
            BaselineDetection(
                label="laptop",
                group="items",
                score=0.92,
                box=[100, 120, 260, 240],
                model="yolo26l",
            )
        ],
    )
    payload = baseline.model_dump_json()
    restored = BaselineResult.model_validate_json(payload)
    assert restored == baseline


def test_scale_baseline_detections_resizes_boxes() -> None:
    baseline = BaselineResult(
        width=320,
        height=240,
        detections=[
            BaselineDetection(
                label="cup",
                group="mess",
                score=0.81,
                box=[50, 60, 100, 120],
                model="yolo26m",
            )
        ],
    )
    scaled = scale_baseline_detections(baseline, target_width=640, target_height=480)
    assert len(scaled) == 1
    assert scaled[0].box == (100, 120, 200, 240)


def test_merge_detections_keeps_higher_score_in_same_group() -> None:
    d1 = RawDetection("laptop", "items", 0.72, (100, 100, 200, 200), "yolo26m")
    d2 = RawDetection("laptop", "items", 0.91, (102, 98, 198, 202), "yolo26l")
    d3 = RawDetection("cup", "mess", 0.80, (300, 200, 360, 270), "yolo26l")

    merged = merge_detections([d1, d2, d3], iou_threshold=0.5)
    assert len(merged) == 2
    assert any(d.model == "yolo26l" and d.score == 0.91 for d in merged)
    assert any(d.group == "mess" and d.label == "cup" for d in merged)


def test_merge_detections_prefers_item_over_mess_across_groups() -> None:
    # A single bottle detected by COCO as mess ("bottle") and YOLOE as item ("water bottle")
    coco_bottle = RawDetection("bottle", "mess", 0.88, (100, 100, 180, 260), "yolo26l")
    yoloe_bottle = RawDetection("water bottle", "items", 0.45, (102, 98, 178, 258), "yoloe-26")

    merged = merge_detections([coco_bottle, yoloe_bottle], iou_threshold=0.5)
    assert len(merged) == 1
    assert merged[0].group == "items"
    assert merged[0].label == "water bottle"


def test_filter_new_detections_drops_baseline_match_regardless_of_group() -> None:
    base = [
        RawDetection("laptop", "items", 0.88, (50, 50, 150, 150), "yolo26l"),
        RawDetection("bottle", "mess", 0.80, (200, 200, 250, 320), "yolo26m"),
    ]
    after = [
        RawDetection("laptop", "items", 0.85, (52, 48, 152, 148), "yolo26l"),
        RawDetection("water bottle", "items", 0.65, (202, 198, 248, 318), "yoloe-26"),
        RawDetection("cell phone", "items", 0.77, (300, 300, 360, 380), "yolo26m"),
    ]
    new_dets = filter_new_detections(after, base, iou_threshold=0.5)
    assert len(new_dets) == 1
    assert new_dets[0].label == "cell phone"


def test_unexplained_diff_ignores_covered_region() -> None:
    base = np.full((480, 640, 3), 200, dtype=np.uint8)
    after = base.copy()
    # Two changed blocks: one covered by a detection, one unexplained
    after[50:150, 50:150] = (30, 30, 30)
    after[300:400, 400:500] = (30, 30, 30)

    covered_det = [RawDetection("backpack", "items", 0.9, (45, 45, 155, 155), "yolo26l")]
    regions = find_unexplained_changes(base, after, covered_det)
    assert len(regions) == 1
    assert compute_iou(tuple(regions[0].box), (400, 300, 500, 400)) > 0.7


def test_mess_score_bounds_and_threshold() -> None:
    score_clean, untidy_clean = compute_mess_score(0, [], (480, 640))
    assert score_clean == 0
    assert untidy_clean is False

    # A single cup (25 points) should not mark the room as untidy
    score_one, untidy_one = compute_mess_score(1, [], (480, 640))
    assert score_one == 25
    assert untidy_one is False

    # Two mess objects (50 points) reach the untidy threshold
    score_two, untidy_two = compute_mess_score(2, [], (480, 640))
    assert score_two == 50
    assert untidy_two is True

    score_messy, untidy_messy = compute_mess_score(10, [], (480, 640))
    assert score_messy == 100
    assert untidy_messy is True


def test_invalid_jpeg_raises_before_inference() -> None:
    valid = _make_jpeg(np.zeros((480, 640, 3), dtype=np.uint8))
    empty_baseline = BaselineResult(width=640, height=480, detections=[])

    with pytest.raises(ValueError):
        analyze_baseline(None, b"bad")  # type: ignore[arg-type]
    with pytest.raises(ValueError):
        run_check(None, empty_baseline, b"bad", valid)  # type: ignore[arg-type]
    with pytest.raises(ValueError):
        run_check(None, empty_baseline, valid, b"bad")  # type: ignore[arg-type]


def test_load_models_uses_absolute_weight_paths_without_chdir(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    from app.vision import config as vision_config

    monkeypatch.setattr(vision_config, "WEIGHTS_DIR", tmp_path / "weights")

    loaded_paths: list[str] = []
    updated_settings: dict[str, str] = {}
    prompt_calls: list[list[str]] = []

    class FakeModel:
        def __init__(self, path: str) -> None:
            loaded_paths.append(path)
            self.names = {0: "laptop", 1: "cup", 2: "bottle", 3: "person"}

        def set_classes(self, prompts: list[str]) -> None:
            prompt_calls.append(list(prompts))

    class FakeSettings:
        def update(self, values: dict[str, str]) -> None:
            updated_settings.update(values)

    fake_ultralytics = types.ModuleType("ultralytics")
    fake_ultralytics.YOLO = FakeModel  # type: ignore[attr-defined]
    fake_ultralytics.YOLOE = FakeModel  # type: ignore[attr-defined]
    fake_ultralytics.settings = FakeSettings()  # type: ignore[attr-defined]
    monkeypatch.setitem(sys.modules, "ultralytics", fake_ultralytics)

    cwd_before = os.getcwd()
    models = load_models()
    assert os.getcwd() == cwd_before
    assert updated_settings == {"weights_dir": str(tmp_path / "weights")}
    assert len(loaded_paths) == 3
    assert all(Path(p).is_absolute() and Path(p).parent == tmp_path / "weights" for p in loaded_paths)
    assert len(prompt_calls) == 1
    assert "water bottle" in prompt_calls[0]
    assert "paper cup" in prompt_calls[0]
    assert set(models.coco_ids_m) == {0, 1, 2}
    assert set(models.coco_ids_l) == {0, 1, 2}


# --- Integration tests on real room photo pairs ---


@pytest.fixture(scope="module")
def loaded_models() -> Models:
    if not (FIXTURES_DIR / "clean_1.jpg").exists():
        pytest.skip("Vision fixture photos not present in tests/vision/fixtures/")
    return load_models()


def _require_pair(name_a: str, name_b: str) -> tuple[bytes, bytes]:
    path_a = FIXTURES_DIR / name_a
    path_b = FIXTURES_DIR / name_b
    if not path_a.exists() or not path_b.exists():
        pytest.skip(f"Fixture pair missing: {name_a}, {name_b}")
    return path_a.read_bytes(), path_b.read_bytes()


def _run_pair(models: Models, base_bytes: bytes, after_bytes: bytes) -> CheckResult:
    baseline = analyze_baseline(models, base_bytes)
    # Exercise JSON round-trip just like the backend database layer
    restored = BaselineResult.model_validate_json(baseline.model_dump_json())
    return run_check(models, restored, base_bytes, after_bytes)


def test_clean_vs_clean(loaded_models: Models) -> None:
    base, after = _require_pair("clean_1.jpg", "clean_2.jpg")
    result = _run_pair(loaded_models, base, after)
    assert isinstance(result, CheckResult)
    assert result.items == []
    assert result.mess == []
    assert result.unexplained == []
    assert result.untidy is False


def test_clean_vs_items(loaded_models: Models) -> None:
    base, after = _require_pair("clean_1.jpg", "items.jpg")
    result = _run_pair(loaded_models, base, after)
    assert len(result.items) >= 1
    assert all(item.crop for item in result.items)


def test_clean_vs_mess(loaded_models: Models) -> None:
    base, after = _require_pair("clean_1.jpg", "mess.jpg")
    result = _run_pair(loaded_models, base, after)
    assert len(result.mess) >= 1
    assert result.untidy is True


def test_clean_vs_moved_chair(loaded_models: Models) -> None:
    base, after = _require_pair("clean_1.jpg", "moved_chair.jpg")
    result = _run_pair(loaded_models, base, after)
    assert result.items == []
    assert result.mess == []
    assert len(result.unexplained) >= 1
