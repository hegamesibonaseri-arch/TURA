#!/usr/bin/env python3
"""Validate Tura style files against Schema/style.schema.json.

Runs in CI on every push, and is handy locally before committing a new style:

    python -m pip install jsonschema
    python Scripts/validate_styles.py                 # validates Styles/*.json
    python Scripts/validate_styles.py path/to/style.json

Exit codes: 0 = all files valid, 1 = at least one problem, 2 = tooling missing.
"""

from __future__ import annotations

import json
import pathlib
import sys

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
SCHEMA_PATH = REPO_ROOT / "Schema" / "style.schema.json"
STYLES_DIR = REPO_ROOT / "Styles"


def load_json(path: pathlib.Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"cannot read {path.name}: {exc}") from exc


def describe(error) -> str:
    location = "/".join(str(part) for part in error.absolute_path) or "<root>"
    return f"{location}: {error.message}"


def main(argv: list[str]) -> int:
    try:
        from jsonschema import Draft7Validator
    except ImportError:
        print(
            "jsonschema is not installed. Run: python -m pip install jsonschema",
            file=sys.stderr,
        )
        return 2

    schema = load_json(SCHEMA_PATH)
    validator = Draft7Validator(schema)

    targets = [pathlib.Path(arg) for arg in argv[1:]] or sorted(STYLES_DIR.glob("*.json"))
    if not targets:
        print(f"No style files found in {STYLES_DIR}", file=sys.stderr)
        return 1

    failures = 0
    seen_ids: dict[str, str] = {}

    for path in targets:
        try:
            data = load_json(path)
        except ValueError as exc:
            print(f"FAIL {path.name}: {exc}")
            failures += 1
            continue

        problems = sorted(validator.iter_errors(data), key=lambda e: list(e.absolute_path))
        if problems:
            failures += 1
            print(f"FAIL {path.name}")
            for problem in problems:
                print(f"       {describe(problem)}")
            continue

        style_id = data.get("id", "")
        if style_id in seen_ids:
            print(
                f"WARN {path.name}: id '{style_id}' is also used by {seen_ids[style_id]}; "
                "one of them silently overrides the other at load time"
            )
        seen_ids[style_id] = path.name
        print(f"ok   {path.name}")

    print(f"\n{len(targets)} file(s) checked, {failures} invalid")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
