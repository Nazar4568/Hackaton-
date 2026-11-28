"""Types shared between the vision module and the backend. JSON shape in docs/MESS_CHECK.md."""
from typing import Any

from pydantic import BaseModel, ConfigDict, Field

Box = tuple[int, int, int, int]  # x1, y1, x2, y2 in pixels


class Models:
    """Loaded weights. Owned by one thread, never shared."""

    def __init__(self, **models: Any) -> None:
        self.__dict__.update(models)


class Detection(BaseModel):
    label: str
    score: float
    box: Box
    model: str
    group: str = Field(description="item | mess")


class BaselineResult(BaseModel):
    width: int
    height: int
    detections: list[Detection] = []


class ItemFound(BaseModel):
    label: str
    score: float
    box: Box
    model: str
    crop: str = Field(description="base64 JPEG of the item only")


class MessFound(BaseModel):
    label: str
    score: float
    box: Box
    model: str


class Unexplained(BaseModel):
    box: Box
    area: int


class CheckResult(BaseModel):
    model_config = ConfigDict(populate_by_name=True)

    items: list[ItemFound] = []
    mess: list[MessFound] = []
    unexplained: list[Unexplained] = []
    mess_score: int = Field(0, alias="messScore")
    untidy: bool = False
    annotated: str = Field("", description="base64 JPEG of the after photo with boxes drawn")
    timing_ms: int = Field(0, alias="timingMs")
