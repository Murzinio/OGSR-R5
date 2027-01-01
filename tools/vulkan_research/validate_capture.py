"""Fail-closed offline validation of one measured Vulkan capture directory."""

import argparse
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
TIMING = HERE.parent / "renderer_research" / "timing"
sys.path.insert(0, str(TIMING))
import replay_timing  # noqa: E402

def validate_capture(directory):
    """Return the validated run for exactly one log/normal-CSV/timing-CSV triple."""
    directory = Path(directory)
    replay_timing.require(directory.is_dir(), f"{directory}: missing capture directory")
    files = [path for path in directory.iterdir() if path.is_file()]
    timing_files = [path for path in files if replay_timing.is_timing_path(path.name)]
    replay_files = [path for path in files if replay_timing.is_replay_path(path.name)]
    legacy_files = [path for path in files if path.name.lower().endswith(replay_timing.LEGACY_SUFFIX)]
    route_files = [path for path in files if path.name.lower().endswith(replay_timing.ROUTE_SUFFIX)]
    replay_timing.require(not legacy_files, "historical bench CSV is not a measured timing input")
    replay_timing.require(not route_files, "route CSV is not a measured replay timing input")
    replay_timing.require(len(timing_files) == 1 and len(replay_files) == 1,
                          "expected exactly one normal replay CSV and one timing CSV")
    timing_path, replay_path = timing_files[0], replay_files[0]
    replay_timing.require(replay_timing.replay_path_for(timing_path).name.lower() == replay_path.name.lower(),
                          "normal and timing CSVs are not siblings")
    return replay_timing.load_run(directory / "game.log", timing_path, replay_path)


# Parses one capture directory, exits 1 on validation/OSError, and prints frame counts, CSV names, and historical exclusions as JSON.
def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args(argv)
    try:
        measured = validate_capture(args.directory)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"error: {exc}\n")
    print(json.dumps({
        "frames": len(measured["timing_rows"]),
        "csv": measured["timing_path"].name,
        "replay_csv": measured["replay_path"].name,
        "historical_exclusions": measured["historical_exclusions"],
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
