"""Pydantic schemas for the vision module public contract."""

from typing import Literal

from pydantic import BaseModel, Field

GroupName = Literal["items", "mess"]


class BaselineDetection(BaseModel):
    label: str
    group: GroupName
    score: float
    box: list[int] = Field(..., min_length=4, max_length=4)
    model: str


class BaselineResult(BaseModel):
    width: int = Field(..., gt=0)
    height: int = Field(..., gt=0)
    detections: list[BaselineDetection] = Field(default_factory=list)


class ItemDetection(BaseModel):
    label: str
    score: float
    box: list[int] = Field(..., min_length=4, max_length=4)
    model: str
    crop: str = ""


class MessDetection(BaseModel):
    label: str
    score: float
    box: list[int] = Field(..., min_length=4, max_length=4)
    model: str


class UnexplainedRegion(BaseModel):
    box: list[int] = Field(..., min_length=4, max_length=4)
    area: int


class CheckResult(BaseModel):
    items: list[ItemDetection] = Field(default_factory=list)
    mess: list[MessDetection] = Field(default_factory=list)
    unexplained: list[UnexplainedRegion] = Field(default_factory=list)
    messScore: int = Field(0, ge=0, le=100)
    untidy: bool = False
    annotated: str = ""
    timingMs: int = Field(0, ge=0)
