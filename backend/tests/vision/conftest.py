"""Ensure backend/ is importable when invoking pytest directly."""

from pathlib import Path
import sys

BACKEND_ROOT = str(Path(__file__).resolve().parents[2])
if BACKEND_ROOT not in sys.path:
    sys.path.insert(0, BACKEND_ROOT)
