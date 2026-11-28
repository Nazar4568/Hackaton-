"""Model loading and synchronous CPU inference for YOLO26 and YOLOE-26."""

from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING, Any

from app.vision import config
from app.vision.schemas import GroupName

if TYPE_CHECKING:
    import numpy as np
    from ultralytics import YOLO, YOLOE


@dataclass(frozen=True)
class RawDetection:
    label: str
    group: GroupName
    score: float
    box: tuple[int, int, int, int]
    model: str


@dataclass(frozen=True)
class Models:
    """Container holding loaded Ultralytics models and class mappings."""

    yolo26m: YOLO
    yolo26l: YOLO
    yoloe26: YOLOE
    coco_ids_m: tuple[int, ...]
    coco_ids_l: tuple[int, ...]
    coco_group_map: dict[str, GroupName]
    yoloe_group_map: dict[str, GroupName]


def load_models() -> Models:
    """Load YOLO26m, YOLO26l, and YOLOE-26 weights on CPU and return a Models handle."""
    from ultralytics import YOLO, YOLOE, settings

    config.WEIGHTS_DIR.mkdir(parents=True, exist_ok=True)
    settings.update({"weights_dir": str(config.WEIGHTS_DIR)})

    coco_group_map: dict[str, GroupName] = {
        **{name: "items" for name in config.COCO_ITEM_CLASSES},
        **{name: "mess" for name in config.COCO_MESS_CLASSES},
    }
    yoloe_prompts = list(config.YOLOE_ITEM_PROMPTS) + list(config.YOLOE_MESS_PROMPTS)
    yoloe_group_map: dict[str, GroupName] = {
        **{name: "items" for name in config.YOLOE_ITEM_PROMPTS},
        **{name: "mess" for name in config.YOLOE_MESS_PROMPTS},
    }

    yolo26m = YOLO(str(config.WEIGHTS_DIR / config.YOLO26M_WEIGHTS))
    yolo26l = YOLO(str(config.WEIGHTS_DIR / config.YOLO26L_WEIGHTS))
    yoloe26 = YOLOE(str(config.WEIGHTS_DIR / config.YOLOE26_WEIGHTS))
    yoloe26.set_classes(yoloe_prompts)

    target_coco = set(coco_group_map.keys())
    coco_ids_m = tuple(
        cls_id for cls_id, name in yolo26m.names.items() if name in target_coco
    )
    coco_ids_l = tuple(
        cls_id for cls_id, name in yolo26l.names.items() if name in target_coco
    )

    return Models(
        yolo26m=yolo26m,
        yolo26l=yolo26l,
        yoloe26=yoloe26,
        coco_ids_m=coco_ids_m,
        coco_ids_l=coco_ids_l,
        coco_group_map=coco_group_map,
        yoloe_group_map=yoloe_group_map,
    )


def _run_detector(
    model: Any,
    model_tag: str,
    image_bgr: np.ndarray,
    conf: float,
    group_map: dict[str, GroupName],
    classes: tuple[int, ...] | None,
) -> list[RawDetection]:
    height, width = image_bgr.shape[:2]
    predict_kwargs: dict[str, Any] = {
        "imgsz": config.INFERENCE_IMGSZ,
        "conf": conf,
        "device": "cpu",
        "verbose": False,
    }
    if classes is not None:
        predict_kwargs["classes"] = list(classes)

    result = model.predict(image_bgr, **predict_kwargs)[0]
    if result.boxes is None or len(result.boxes) == 0:
        return []

    output: list[RawDetection] = []
    for box in result.boxes:
        cls_id = int(box.cls[0].item())
        label = result.names[cls_id]
        group = group_map.get(label)
        if group is None:
            continue

        x1_f, y1_f, x2_f, y2_f = box.xyxy[0].tolist()
        x1 = max(0, min(width - 1, int(round(x1_f))))
        y1 = max(0, min(height - 1, int(round(y1_f))))
        x2 = max(0, min(width, int(round(x2_f))))
        y2 = max(0, min(height, int(round(y2_f))))
        if x2 <= x1 or y2 <= y1:
            continue

        output.append(
            RawDetection(
                label=label,
                group=group,
                score=round(float(box.conf[0].item()), 4),
                box=(x1, y1, x2, y2),
                model=model_tag,
            )
        )
    return output


def detect_all(models: Models, image_bgr: np.ndarray) -> list[RawDetection]:
    """Run all three detectors on a single BGR image on CPU."""
    detections: list[RawDetection] = []
    detections.extend(
        _run_detector(
            model=models.yolo26m,
            model_tag="yolo26m",
            image_bgr=image_bgr,
            conf=config.COCO_CONF_THRESHOLD,
            group_map=models.coco_group_map,
            classes=models.coco_ids_m,
        )
    )
    detections.extend(
        _run_detector(
            model=models.yolo26l,
            model_tag="yolo26l",
            image_bgr=image_bgr,
            conf=config.COCO_CONF_THRESHOLD,
            group_map=models.coco_group_map,
            classes=models.coco_ids_l,
        )
    )
    detections.extend(
        _run_detector(
            model=models.yoloe26,
            model_tag="yoloe-26",
            image_bgr=image_bgr,
            conf=config.YOLOE_CONF_THRESHOLD,
            group_map=models.yoloe_group_map,
            classes=None,
        )
    )
    return detections
