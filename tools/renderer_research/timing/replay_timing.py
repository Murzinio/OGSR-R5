# Combined from the DX12 and Vulkan copies by claude-sonnet-5-6.
# Replay schema detection through the CSV parser by claude-sonnet-5-6.
"""Strict, CPU-only validation for measured ImmersionReplay timing captures.

A live capture has three distinct artifacts: the normal replay ``.csv``, its
sibling ``.timing.csv``, and the game log.  The timing CSV contains measured
frame times; the normal CSV contains script/input state.  Neither artifact is
optional, and the historical ``.bench.csv`` format is deliberately not
accepted by this module.
"""

import csv
import math
import ntpath
import re
from pathlib import Path

TIMING_SUFFIX = ".timing.csv"
REPLAY_SUFFIX = ".csv"
ROUTE_SUFFIX = ".route.csv"
LEGACY_SUFFIX = ".bench.csv"
PACING_FIELDS = ("present_samples", "max_fps_lock", "vsync_frames", "vulkan_frames")
UNCAPPED_VULKAN_MODES = {"VK_PRESENT_MODE_MAILBOX_KHR", "VK_PRESENT_MODE_IMMEDIATE_KHR"}
TIMING_COLUMNS = (
    "engine_frame", "replay_frame", "play_frame", "frame_ms", "seg_name",
    "marker", "flash", "zoomed", "last_sample",
)
# Two producers: R5 DX12 writes REPLAY_COLUMNS exactly. The Vulkan-era producer writes
# VULKAN_REPLAY_COLUMNS (literal-zero z/pip) and may append diagnostic columns.
REPLAY_COLUMNS = (
    "frame", "t_ms", "dt", "zoom", "in_dx", "in_dy", "cam_yaw",
    "cam_pitch", "actions", "marker",
)
VULKAN_REPLAY_COLUMNS = REPLAY_COLUMNS[:4] + ("z", "pip") + REPLAY_COLUMNS[4:]
SEGMENT_NAME = re.compile(r"[A-Za-z0-9_-]{1,32}\Z", re.ASCII)
UINT = re.compile(r"[0-9]+\Z", re.ASCII)
INT = re.compile(r"-?[0-9]+\Z", re.ASCII)
NUMBER = re.compile(r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?\Z", re.ASCII)
# Reference mode records its first frame at the logged reference start
# (ImmersionReplay.cpp AlignReferenceStart runs once per reference run, right after
# the replay CSV opens), so a reference run's timing CSV must begin at that device
# frame. Logs without a reference start line are legitimate non-reference runs and
# skip the cross-check.
REFERENCE_START = re.compile(
    r"immersion_sim: reference start tick=([0-9]+) dev_frame=([0-9]+) ms=([0-9]+)"
    r" rng_reseeded=1 physics_remainder_reset=([01])$")
# Producers without the reference-seed fix log only the tick and device frame.
REFERENCE_START_SHORT = re.compile(
    r"immersion_sim: reference start tick=([0-9]+) dev_frame=([0-9]+)(?=\s|$)")
PIP_ONLY_COLUMNS = ("counted", "aimed", "snap_ok", "pip", "pip_ran")
HISTORICAL_EXCLUSIONS = (
    "fork-only PiP columns counted/aimed/snap_ok/pip/pip_ran are not emitted "
    "by .timing.csv; historical PiP qualification is not claimed",
)


class HistoricalMetricsUnavailable(ValueError):
    """Raised when a caller requires metrics absent from the new producer."""


# Raises ValueError with the message when the condition does not hold.
def require(condition, message):
    if not condition:
        raise ValueError(message)


# True when a path is a timing CSV (timing suffix).
def is_timing_path(path):
    return str(path).lower().endswith(TIMING_SUFFIX)


# True when a path is a replay CSV and not a timing/route/legacy CSV.
def is_replay_path(path):
    name = str(path).lower()
    return name.endswith(REPLAY_SUFFIX) and not name.endswith(
        (TIMING_SUFFIX, ROUTE_SUFFIX, LEGACY_SUFFIX)
    )


# True when run metadata points at timing data (timing csv or replay_csv).
def metadata_uses_timing(meta):
    return isinstance(meta, dict) and (
        is_timing_path(meta.get("csv", "")) or "replay_csv" in meta
    )


def archive_uses_timing(entries):
    """Detect the new format without misclassifying old normal/bench pairs."""
    for path in entries:
        path = Path(path)
        if is_timing_path(path.name):
            return True
        if path.name.lower().endswith(".log") and path.is_file():
            text = path.read_bytes().decode("utf-8-sig", errors="replace")
            if "immersion_timing:" in text:
                return True
    return False


def timing_path_for(replay_path):
    """Return the producer's sibling path for a normal replay CSV."""
    replay_path = Path(replay_path)
    require(is_replay_path(replay_path), f"{replay_path}: not a normal replay CSV")
    return replay_path.with_name(replay_path.name[:-len(REPLAY_SUFFIX)] + TIMING_SUFFIX)


def replay_path_for(timing_path):
    """Return the normal replay CSV sibling for a timing CSV."""
    timing_path = Path(timing_path)
    require(is_timing_path(timing_path), f"{timing_path}: not a timing CSV")
    return timing_path.with_name(timing_path.name[:-len(TIMING_SUFFIX)] + REPLAY_SUFFIX)


# Reads a CSV whose parsed header selects (columns, allow_extra) through schema;
# malformed CSVs raise ValueError.
def _read_csv(path, schema):
    try:
        return _read_csv_records(path, schema)
    except csv.Error as exc:
        raise ValueError(f"{path}: malformed CSV: {exc}") from exc


# Reads CSV records from a non-empty existing file; raises on missing/empty/malformed.
def _read_csv_records(path, schema):
    path = Path(path)
    require(path.is_file(), f"{path}: missing CSV")
    require(path.stat().st_size > 0, f"{path}: empty CSV")
    require(path.read_bytes().endswith(b"\n"), f"{path}: truncated CSV (no final newline)")
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.reader(stream, strict=True)
        try:
            header = next(reader)
        except StopIteration:
            raise ValueError(f"{path}: empty CSV") from None
        columns, allow_extra = schema(header)
        prefix = header[:len(columns)]
        require(prefix == list(columns) and len(header) == len(set(header)) and
                (allow_extra or len(header) == len(columns)), (
            f"{path}: expected header {','.join(columns)}"
            f"{' with optional diagnostic columns' if allow_extra else ' exactly'}; got {','.join(header)}"
        ))
        rows = []
        for values in reader:
            row_number = len(rows)
            require(len(values) == len(header), (
                f"{path}: row {row_number}: expected {len(header)} fields, got {len(values)}"
            ))
            require(all("\x00" not in value for value in values),
                    f"{path}: row {row_number}: NUL in CSV field")
            rows.append(dict(zip(header, values)))
    require(rows, f"{path}: CSV has no rows")
    return rows


# Reads a timing CSV (the TIMING_COLUMNS schema).
def read_timing_csv(path):
    return _read_csv(path, lambda header: (TIMING_COLUMNS, False))


# Picks the replay layout from parsed header cells, so quoted names count.
# The header picks the producer: never infer pip from zoomed.
def _replay_schema(header):
    if header[4:6] == ["z", "pip"]:
        return VULKAN_REPLAY_COLUMNS, True
    return REPLAY_COLUMNS, False


# Reads a replay CSV in either producer's layout.
def read_replay_csv(path):
    return _read_csv(path, _replay_schema)


# The exactly-one log line containing a token; raises unless there is exactly one.
def _one(lines, token, pattern, source):
    hits = [(index, line) for index, line in enumerate(lines) if token in line]
    require(len(hits) == 1, f"{source}: expected exactly one {token} line")
    index, line = hits[0]
    match = re.search(pattern, line)
    require(match is not None, f"{source}: malformed {token} line")
    return index, match


# Requires frame-pacing evidence in the log unless historical runs are allowed.
def _validate_pacing(lines, start_index, timing_index, frames, source, allow_historical):
    token = "immersion_timing_pacing:"
    if not any(token in line for line in lines):
        require(allow_historical, f"{source}: missing frame pacing evidence")
        return None

    index, evidence = _one(
        lines, token,
        r"immersion_timing_pacing: present_samples=(?P<present_samples>[0-9]+)"
        r" max_fps_lock=(?P<max_fps_lock>[0-9]+)"
        r" vsync_frames=(?P<vsync_frames>[0-9]+)"
        r" vulkan_frames=(?P<vulkan_frames>[0-9]+)$", source)
    require(start_index < index < timing_index,
            f"{source}: frame pacing evidence outside the completed capture")
    pacing = {name: int(evidence.group(name)) for name in PACING_FIELDS}
    require(pacing["present_samples"] == frames > 0,
            f"{source}: frame pacing sample count does not match timing frames")
    require(pacing["max_fps_lock"] == 0,
            f"{source}: FPS lock active (max {pacing['max_fps_lock']} FPS)")
    require(pacing["vsync_frames"] == 0,
            f"{source}: DXGI VSync active on {pacing['vsync_frames']} frames")
    require(pacing["vulkan_frames"] in (0, frames),
            f"{source}: mixed or invalid present backend counts")
    if pacing["vulkan_frames"]:
        # The last creation before recording sets the initial mode. Include every
        # recreation during recording because each can fall back to FIFO.
        initial = None
        changes = []
        for index, line in enumerate(lines[:timing_index]):
            if "R5VK game vkwsi: swapchain " not in line:
                continue
            match = re.search(
                r"R5VK game vkwsi: swapchain [0-9]+x[0-9]+ \S+ (\S+) "
                r"images=[0-9]+ retired=[0-9]+$", line)
            mode = match.group(1) if match else None
            if index < start_index:
                initial = mode
            else:
                changes.append(mode)
        require(initial is not None, f"{source}: missing initial Vulkan present mode evidence")
        require(all(mode in UNCAPPED_VULKAN_MODES for mode in [initial, *changes]),
                f"{source}: Vulkan present mode is capped or unknown")
        pacing["vulkan_modes"] = [initial, *changes]
    return pacing


def parse_log_lines(lines, source="<log>", *, allow_historical=False):
    """Parse and strictly bound one replay lifecycle in *lines*."""
    lines = list(lines)
    require(not any("[pip_bench]" in line for line in lines),
            f"{source}: historical pip_bench lifecycle is not a live timing capture")
    start_index, start = _one(
        lines, "immersion_replay: start",
        r"immersion_replay: start (.+) csv=(.+)$", source,
    )
    done_index, done = _one(
        lines, "immersion_replay: done",
        r"immersion_replay: done frames=([0-9]+) csv=(.+)$", source,
    )
    timing_lines = [(index, line) for index, line in enumerate(lines)
                    if "immersion_timing:" in line]
    require(len(timing_lines) == 1,
            f"{source}: expected exactly one immersion_timing completion line")
    timing_index, timing_line = timing_lines[0]
    timing = re.search(r"immersion_timing: done frames=([0-9]+) csv=(.+)$", timing_line)
    require(timing is not None,
            f"{source}: malformed, failed or duplicate immersion_timing lifecycle")
    require(start_index < timing_index < done_index,
            f"{source}: replay/timing completion lines are out of order")
    require(not any("immersion_replay: error" in line for line in lines),
            f"{source}: replay reported an error")

    frames = int(timing.group(1))
    pacing = _validate_pacing(lines, start_index, timing_index, frames, source, allow_historical)

    markers = []
    flashes = []
    for index, line in enumerate(lines):
        if "immersion_replay: marker" in line:
            match = re.search(r"immersion_replay: marker (.+) frame=([0-9]+)$", line)
            require(match is not None, f"{source}: malformed replay marker line")
            require(start_index < index < timing_index,
                    f"{source}: replay marker outside the completed capture")
            markers.append((match.group(1), int(match.group(2))))
        if "immersion_replay: flash" in line:
            match = re.search(r"immersion_replay: flash frame=([0-9]+)$", line)
            require(match is not None, f"{source}: malformed replay flash line")
            require(start_index < index < timing_index,
                    f"{source}: replay flash outside the completed capture")
            flashes.append(int(match.group(1)))
    reference = [line for line in lines if "immersion_sim: reference start" in line]
    reference_dev_frame = None
    reference_short = False
    if reference:
        require(len(reference) == 1,
                f"{source}: expected exactly one immersion_sim reference start line")
        match = REFERENCE_START.search(reference[0])
        if match is None and " ms=" not in reference[0] and "rng_reseeded" not in reference[0]:
            match = REFERENCE_START_SHORT.search(reference[0])
            reference_short = match is not None
        require(match is not None,
                f"{source}: malformed immersion_sim reference start line")
        reference_dev_frame = int(match.group(2))
    return {
        "start_csv": start.group(2).strip(),
        "done_csv": done.group(2).strip(),
        "timing_csv": timing.group(2).strip(),
        "reference_short": reference_short,
        "done_frames": int(done.group(1)),
        "timing_frames": frames,
        "pacing": pacing,
        "markers": markers,
        "flashes": flashes,
        "reference_dev_frame": reference_dev_frame,
    }


# Reads and parses a non-empty log file into a run.
def read_log(path, *, allow_historical=False):
    path = Path(path)
    require(path.is_file(), f"{path}: missing log")
    require(path.stat().st_size > 0, f"{path}: empty log")
    text = path.read_bytes().decode("utf-8-sig")
    return parse_log_lines(text.splitlines(), str(path), allow_historical=allow_historical)


# Normalises a path for comparison (normcase + normpath).
def _norm_path(value):
    return ntpath.normcase(ntpath.normpath(str(value).strip()))


def _path_matches(logged, actual, prefix=""):
    """Allow an archive's run prefix, but never a different basename."""
    actual_name = Path(actual).name
    if prefix:
        require(actual_name.startswith(prefix),
                f"{actual}: archived filename lacks expected prefix {prefix}")
        actual_name = actual_name[len(prefix):]
    return (_norm_path(logged) == _norm_path(actual) or
            ntpath.basename(str(logged).strip()).lower() == actual_name.lower())


# Parses a uint CSV cell; raises naming path, row and column.
def _uint(value, name, path, row):
    require(isinstance(value, str) and UINT.fullmatch(value) is not None,
            f"{path}: row {row}: invalid {name}")
    result = int(value)
    require(result < 2**32, f"{path}: row {row}: {name} out of range")
    return result


# Parses an int CSV cell; raises naming path, row and column.
def _integer(value, name, path, row):
    require(isinstance(value, str) and INT.fullmatch(value) is not None,
            f"{path}: row {row}: invalid {name}")
    return int(value)


# Parses a finite number CSV cell; raises naming path, row and column.
def _number(value, name, path, row, positive=False, nonnegative=False):
    require(isinstance(value, str) and NUMBER.fullmatch(value) is not None,
            f"{path}: row {row}: invalid {name}")
    try:
        result = float(value)
    except (TypeError, ValueError):
        raise ValueError(f"{path}: row {row}: invalid {name}") from None
    require(math.isfinite(result), f"{path}: row {row}: invalid {name}")
    if positive:
        require(result > 0, f"{path}: row {row}: {name} must be positive")
    if nonnegative:
        require(result >= 0, f"{path}: row {row}: {name} must be non-negative")
    return result


# Checks CSV rows carry exactly the expected columns and at least one row exists.
def _check_columns(rows, columns, path, allow_extra=False):
    require(rows, f"{path}: CSV has no rows")
    expected = set(columns)
    for index, row in enumerate(rows):
        require(isinstance(row, dict) and expected <= set(row) and
                (allow_extra or set(row) == expected) and None not in row,
                f"{path}: row {index}: malformed CSV columns")
        require(all(value is not None for value in row.values()),
                f"{path}: row {index}: missing CSV field")


def validate_records(lines, timing_rows, replay_rows, timing_path,
                     replay_path=None, source="<log>", path_prefix="",
                     expected_fixed_dt=None, *, allow_historical=False):
    """Validate already-read rows against one strict replay lifecycle.

    ``timing_path`` and ``replay_path`` are the archived paths used for binding
    the log's original paths.  ``path_prefix`` permits names such as
    ``1a-sample.timing.csv`` in flat series archives. Explicitly set
    ``allow_historical=True`` to validate older recordings for structural
    integrity. Those without pacing evidence return ``log["pacing"] = None``.
    """
    timing_path = Path(timing_path)
    require(is_timing_path(timing_path), f"{timing_path}: expected .timing.csv")
    replay_path = Path(replay_path) if replay_path is not None else replay_path_for(timing_path)
    require(is_replay_path(replay_path), f"{replay_path}: expected normal replay .csv")
    _check_columns(timing_rows, TIMING_COLUMNS, timing_path)
    vulkan = bool(replay_rows) and isinstance(replay_rows[0], dict) and "pip" in replay_rows[0]
    _check_columns(replay_rows, VULKAN_REPLAY_COLUMNS if vulkan else REPLAY_COLUMNS, replay_path,
                   allow_extra=vulkan)
    log = parse_log_lines(lines, source, allow_historical=allow_historical)
    require(not (vulkan and log["reference_short"]),
            f"{source}: malformed immersion_sim reference start line")
    require(all(log[name] for name in ("start_csv", "done_csv", "timing_csv")),
            f"{source}: empty replay or timing CSV path")
    require(log["done_frames"] == log["timing_frames"] == len(timing_rows) == len(replay_rows),
            f"{source}: replay/timing row counts do not match the completion logs")
    require(_norm_path(log["start_csv"]) == _norm_path(log["done_csv"]),
            f"{source}: normal replay start/done CSV paths differ")
    require(_path_matches(log["done_csv"], replay_path, path_prefix),
            f"{source}: normal replay CSV path does not match {replay_path}")
    require(_path_matches(log["timing_csv"], timing_path, path_prefix),
            f"{source}: timing CSV path does not match {timing_path}")

    times = []
    engine_frames = []
    csv_markers = []
    segment_markers = []
    flash_frames = []
    play_frame = 0
    active_segment = ""
    previous_t = None
    nonflash_dt = []
    for index, (row, replay) in enumerate(zip(timing_rows, replay_rows)):
        tag = f"{timing_path}: row {index}"
        replay_tag = f"{replay_path}: row {index}"
        require(_uint(row["replay_frame"], "replay_frame", timing_path, index) == index,
                f"{tag}: replay_frame must be consecutive from zero")
        require(_uint(replay["frame"], "frame", replay_path, index) == index,
                f"{replay_tag}: frame must be consecutive from zero")
        engine_frames.append(_uint(row["engine_frame"], "engine_frame", timing_path, index))
        times.append(_number(row["frame_ms"], "frame_ms", timing_path, index, positive=True))
        for name in ("flash", "zoomed", "last_sample"):
            require(row[name] in ("0", "1"), f"{tag}: invalid {name}")
        require(row["last_sample"] == ("1" if index == len(timing_rows) - 1 else "0"),
                f"{tag}: last_sample must be 1 on the final row only")
        require(row["marker"] == replay["marker"],
                f"{tag}: timing and normal replay markers differ")
        marker = row["marker"]
        require("\x00" not in marker and "\x00" not in row["seg_name"],
                f"{tag}: NUL in marker or segment")
        flash = row["flash"] == "1"
        require(flash == (marker == "flash"), f"{tag}: flash flag and marker disagree")
        if flash:
            require(row["play_frame"] == "-1", f"{tag}: flash row must have play_frame=-1")
            flash_frames.append(index)
        else:
            require(_integer(row["play_frame"], "play_frame", timing_path, index) == play_frame,
                    f"{tag}: play_frame out of order (expected {play_frame})")
            play_frame += 1
        labels = marker.split("+") if marker else []
        require(all(labels), f"{tag}: empty marker component")
        for label in labels:
            if label == "flash":
                continue
            csv_markers.append((label, index))
            if label == "seg_end":
                segment_markers.append((label, index))
                active_segment = ""
            elif label.startswith("seg:"):
                name = label[4:]
                require(SEGMENT_NAME.fullmatch(name) is not None,
                        f"{tag}: invalid segment marker {label}")
                segment_markers.append((label, index))
                active_segment = name
        expected_segment = "" if flash else active_segment
        require(row["seg_name"] == expected_segment,
                f"{tag}: seg_name {row['seg_name']!r} does not match marker state {expected_segment!r}")
        if row["seg_name"]:
            require(SEGMENT_NAME.fullmatch(row["seg_name"]) is not None,
                    f"{tag}: invalid seg_name")

        t_ms = _number(replay["t_ms"], "t_ms", replay_path, index, nonnegative=True)
        require(previous_t is None or t_ms >= previous_t,
                f"{replay_tag}: t_ms moves backwards")
        previous_t = t_ms
        dt = _number(replay["dt"], "dt", replay_path, index, positive=True)
        if not flash:
            nonflash_dt.append(dt)
        for name in ("zoom", "in_dx", "in_dy", "cam_yaw", "cam_pitch") + (("z",) if vulkan else ()):
            _number(replay[name], name, replay_path, index)
        require(not vulkan or replay["pip"] in ("0", "1"), f"{replay_tag}: invalid pip")
        require("\x00" not in replay["actions"], f"{replay_tag}: NUL in actions")

    require(not active_segment, f"{timing_path}: unclosed segment at end of capture")
    require(all(b == a + 1 for a, b in zip(engine_frames, engine_frames[1:])),
            f"{timing_path}: engine_frame not consecutive")
    if log["reference_dev_frame"] is not None:
        dev_frame = log["reference_dev_frame"]
        first = engine_frames[0]
        require(dev_frame == first,
                f"{source}: reference start dev_frame={dev_frame} does not match "
                f"first timing engine_frame={first}")
    require(csv_markers == log["markers"],
            f"{timing_path}: CSV marker frames do not match log marker frames")
    require(flash_frames == log["flashes"],
            f"{timing_path}: flash rows do not match log flash frames")
    fixed_dt = None
    if expected_fixed_dt is not None:
        require(isinstance(expected_fixed_dt, (int, float)) and
                math.isfinite(expected_fixed_dt) and expected_fixed_dt > 0,
                "fixed_dt expectation must be positive and finite")
        require(nonflash_dt, f"{replay_path}: no non-flash rows for fixed_dt validation")
        ordered_dt = sorted(nonflash_dt)
        fixed_dt = ordered_dt[len(ordered_dt) // 2]
        require(all(abs(value - fixed_dt) <= max(1e-12, abs(fixed_dt) * 1e-9)
                    for value in nonflash_dt),
                f"{replay_path}: dt is not stable (fixed_dt required)")
        require(abs(fixed_dt - expected_fixed_dt) / expected_fixed_dt <= 0.01,
                f"{replay_path}: dt {fixed_dt} disagrees with fixed_dt {expected_fixed_dt}")
    return {
        "timing_path": timing_path,
        "replay_path": replay_path,
        "timing_rows": timing_rows,
        "replay_rows": replay_rows,
        "rows": timing_rows,
        "frame_ms": times,
        "engine_frames": engine_frames,
        "segment_markers": segment_markers,
        "markers": csv_markers,
        "flash_frames": flash_frames,
        "fixed_dt": fixed_dt,
        "log": log,
        "historical_exclusions": list(HISTORICAL_EXCLUSIONS),
    }


def load_run(log_path, timing_path, replay_path=None, path_prefix="",
             expected_fixed_dt=None, *, allow_historical=False):
    """Read and validate a complete log/normal-CSV/timing-CSV triple."""
    log_path = Path(log_path)
    timing_path = Path(timing_path)
    replay_path = Path(replay_path) if replay_path is not None else replay_path_for(timing_path)
    require(log_path.is_file(), f"{log_path}: missing log")
    require(log_path.stat().st_size > 0, f"{log_path}: empty log")
    lines = log_path.read_bytes().decode("utf-8-sig").splitlines()
    timing_rows = read_timing_csv(timing_path)
    replay_rows = read_replay_csv(replay_path)
    return validate_records(lines, timing_rows, replay_rows, timing_path,
                            replay_path, str(log_path), path_prefix,
                            expected_fixed_dt, allow_historical=allow_historical)


def segment_rows(run, expected_markers, rows_per_segment):
    """Return exact, closed segment row spans from a validated run."""
    expected_markers = tuple(expected_markers)
    require(expected_markers and len(expected_markers) % 2 == 0 and rows_per_segment > 0,
            "invalid segment expectation")
    markers = run["segment_markers"]
    require([label for label, _ in markers] == list(expected_markers),
            f"{run['timing_path']}: expected segment markers {list(expected_markers)}, "
            f"found {[label for label, _ in markers]}")
    rows = run["timing_rows"]
    result = {}
    covered = set()
    for offset in range(0, len(markers), 2):
        start_label, first = markers[offset]
        end_label, end = markers[offset + 1]
        require(start_label.startswith("seg:") and end_label == "seg_end",
                f"{run['timing_path']}: segment markers must alternate start/seg_end")
        name = start_label[4:]
        require(name not in result, f"{run['timing_path']}: duplicate segment {name}")
        require(end > first and end - first == rows_per_segment,
                f"{run['timing_path']}: segment {name} has {end - first}/{rows_per_segment} rows")
        span = list(range(first, end))
        require(all(rows[index]["seg_name"] == name and rows[index]["flash"] == "0"
                    and rows[index]["last_sample"] == "0" for index in span),
                f"{run['timing_path']}: invalid rows inside segment {name}")
        require(rows[end]["seg_name"] == "",
                f"{run['timing_path']}: seg_end must close segment {name}")
        result[name] = [rows[index] for index in span]
        covered.update(span)
    require(all(not row["seg_name"] for index, row in enumerate(rows) if index not in covered),
            f"{run['timing_path']}: segment rows outside the expected closed spans")
    return result


# The stationary segment rows: seg:still rows for plays 250..649.
def stationary_rows(run, require_zoomed=False):
    rows = segment_rows(run, ("seg:still", "seg_end"), 400)["still"]
    require([int(row["play_frame"]) for row in rows] == list(range(250, 650)),
            f"{run['timing_path']}: still play frames must be 250..649")
    if require_zoomed:
        require(all(row["zoomed"] == "1" for row in rows),
                f"{run['timing_path']}: still segment must remain zoomed")
    return rows


# Stationary frame times (matched runs use rows 64..319 of the segment).
def stationary_times(run, matched=False, require_zoomed=False):
    rows = stationary_rows(run, require_zoomed=require_zoomed)
    if matched:
        rows = rows[64:320]
    return [float(row["frame_ms"]) for row in rows]


# Frame times per named segment over its marker rows.
def segment_times(run, expected_markers, rows_per_segment):
    return {name: [float(row["frame_ms"]) for row in rows]
            for name, rows in segment_rows(run, expected_markers, rows_per_segment).items()}


def require_historical_metrics(metrics=PIP_ONLY_COLUMNS):
    """Fail rather than fabricate removed fork-only PiP measurements."""
    raise HistoricalMetricsUnavailable(
        "historical fork-only metrics unavailable in .timing.csv: " + ", ".join(metrics) +
        "; use the explicitly historical .bench.csv analyzer for old archives"
    )
