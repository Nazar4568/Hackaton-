"""CLI utility for quick room checks: python -m app.vision.cli baseline.jpg after.jpg"""

import argparse
import base64
import json
from pathlib import Path

from app.vision import analyze_baseline, load_models, run_check


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Run room check on baseline and after JPEG photos."
    )
    parser.add_argument("baseline", type=Path, help="Path to clean baseline JPEG photo")
    parser.add_argument("after", type=Path, help="Path to after-booking JPEG photo")
    parser.add_argument(
        "--out",
        type=Path,
        default=Path("annotated.jpg"),
        help="Path to save the annotated JPEG image (default: annotated.jpg)",
    )
    parser.add_argument(
        "--compact",
        action="store_true",
        help="Omit base64 image payloads when printing JSON to stdout",
    )
    args = parser.parse_args()

    baseline_bytes = args.baseline.read_bytes()
    after_bytes = args.after.read_bytes()

    models = load_models()
    baseline = analyze_baseline(models, baseline_bytes)
    result = run_check(models, baseline, baseline_bytes, after_bytes)

    args.out.write_bytes(base64.b64decode(result.annotated))

    if args.compact:
        data = result.model_dump()
        data["annotated"] = f"<base64 jpeg, {len(result.annotated)} chars>"
        for item in data["items"]:
            item["crop"] = f"<base64 jpeg, {len(item['crop'])} chars>"
        print(json.dumps(data, indent=2))
    else:
        print(result.model_dump_json(indent=2))


if __name__ == "__main__":
    main()
