"""Public interface for the room check vision module."""

from __future__ import annotations

from typing import TYPE_CHECKING

from app.vision.schemas import BaselineResult, CheckResult

if TYPE_CHECKING:
    from app.vision.models import Models


def load_models() -> Models:
    """Load all weights once on CPU. Called by the vision worker thread at startup."""
    from app.vision.models import load_models as _load_models

    return _load_models()


def analyze_baseline(models: Models, baseline_jpeg: bytes) -> BaselineResult:
    """Run detection on a clean baseline photo. The backend stores the result as JSON."""
    from app.vision.pipeline import analyze_baseline as _analyze_baseline

    return _analyze_baseline(models, baseline_jpeg)


def run_check(
    models: Models,
    baseline: BaselineResult,
    baseline_jpeg: bytes,
    after_jpeg: bytes,
) -> CheckResult:
    """Find what is new in the after photo compared with the stored baseline."""
    from app.vision.pipeline import run_check as _run_check

    return _run_check(models, baseline, baseline_jpeg, after_jpeg)


def __getattr__(name: str):
    if name == "Models":
        from app.vision.models import Models

        return Models
    raise AttributeError(f"module {__name__!r} has no attribute {name!r}")


__all__ = [
    "Models",
    "BaselineResult",
    "CheckResult",
    "load_models",
    "analyze_baseline",
    "run_check",
]
