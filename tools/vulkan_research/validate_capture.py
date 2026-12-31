"""Fail-closed offline validation of one measured Vulkan capture directory."""

import argparse
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
TIMING = HERE.parent / "renderer_research" / "timing"
sys.path.insert(0, str(TIMING))
import replay_timing  # noqa: E402

# Reference mode records its first frame at the logged reference start
# (ImmersionReplay.cpp AlignReferenceStart runs once per reference run, right after
# the replay CSV opens), so a reference run's timing CSV must begin at that device
# frame. Logs without a reference start line are legitimate non-reference runs and
# skip the cross-check.
REFERENCE_START = re.compile(
    r"immersion_sim: reference start tick=([0-9]+) dev_frame=([0-9]+) ms=([0-9]+)"
    r" rng_reseeded=1 physics_remainder_reset=([01])$")


def cross_check_reference_start(log_path, measured):
    """Fail closed when a reference run's log disagrees with the timing CSV."""
    log_path = Path(log_path)
    lines = [line for line in log_path.read_bytes().decode("utf-8-sig").splitlines()
             if "immersion_sim: reference start" in line]
    if not lines:
        return
    replay_timing.require(len(lines) == 1,
                          f"{log_path}: expected exactly one immersion_sim reference start line")
    match = REFERENCE_START.search(lines[0])
    replay_timing.require(match is not None,
                          f"{log_path}: malformed immersion_sim reference start line")
    dev_frame = int(match.group(2))
    first = int(measured["timing_rows"][0]["engine_frame"])
    replay_timing.require(dev_frame == first,
                          f"{log_path}: reference start dev_frame={dev_frame} does not match "
                          f"first timing engine_frame={first}")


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
    measured = replay_timing.load_run(directory / "game.log", timing_path, replay_path)
    cross_check_reference_start(directory / "game.log", measured)
    return measured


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
