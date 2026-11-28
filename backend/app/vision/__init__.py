"""Room check models. Spec: docs/MESS_CHECK.md.

The rest of the backend uses only load_models, analyze_baseline and run_check.
All three are synchronous and run in the single vision worker thread.
This file holds the interface and types. The implementation replaces the stubs below.
"""
from app.vision.types import BaselineResult, CheckResult, Models

__all__ = ["BaselineResult", "CheckResult", "Models", "load_models", "analyze_baseline", "run_check"]


def load_models() -> Models:
    """Load all weights once. Called by the vision worker thread at startup."""
    raise NotImplementedError("vision module not implemented yet")


def analyze_baseline(models: Models, baseline_jpeg: bytes) -> BaselineResult:
    """Run detection on a clean baseline photo. The backend stores the result as JSON."""
    raise NotImplementedError("vision module not implemented yet")


def run_check(models: Models, baseline: BaselineResult, baseline_jpeg: bytes, after_jpeg: bytes) -> CheckResult:
    """Find what is new in the after photo compared with the stored baseline."""
    raise NotImplementedError("vision module not implemented yet")
