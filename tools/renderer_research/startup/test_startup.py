#!/usr/bin/env python3
"""Tests for startup.py. Author: Muse Ember 1.1

Synthetic logs shaped like the real ones (prefix, singleton markers).
Run: py -3 -m unittest discover -s tools/renderer_research/startup -p "test_*.py"
"""

from __future__ import annotations

import io
import json
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

import startup


# Wraps messages with the fixed synthetic timestamp/thread log header.
def log(*messages: str) -> list[str]:
    return [f"[13.12.26 13:42:24.918] [13036] {m}" for m in messages]


R4_OK = log(
    "R5START requested=renderer_r4",
    "R5START active=renderer_r4 d3d11 vendor=10de device=2204 size=2560x1440 feature=b100",
    "R5AA taa=1352 other=0",
)

COMPAT_OK = log(
    "R5START requested=renderer_r5",
    "R5START active=renderer_r5 d3d12 11on12 vendor=10de device=2204 size=2560x1440 feature=b100",
    "R5PRESENT first d3d12",
    "R5AA taa=1893 other=0",
    "R5DEBUG enabled=0 errors=0 warnings=0",
    "R5END retired=1921",
)

NATIVE_OK = log(
    "R5NATIVE requested=renderer_r5_native",
    "R5NATIVE active=renderer_r5_native api=d3d12 mode=hybrid partial=1 d11on12=1 world=r4 present=unwrap vendor=10de device=2204 size=2560x1440",
    "R5NATIVE services=load,resources,world,ui,imgui",
    "R5NATIVE first_present=1",
    "R5AA taa=9 other=0",
    "R5NATIVE debug=0 errors=0 warnings=0",
    "R5NATIVE end presents=10 retired=10",
)


NATIVE_MEM_OK = NATIVE_OK[:5] + [
    "[13.12.26 13:42:48.393] [13036] R5MEM uploads=30 verified=10 tables=10 epochs=10",
] + NATIVE_OK[5:]

NATIVE_PIPE_OK = NATIVE_MEM_OK[:6] + [
    "[13.12.26 13:42:48.393] [13036] R5PIPE draws=10 verified=10 psos=1 hits=1",
] + NATIVE_MEM_OK[6:]


# --mode live (N3 -level_live): native contract with world=static
# present=direct, services without world, R5AA taa=0, implicit R5MEM+R5PIPE,
# and LEVELIVE present receipts (synthetic until an N3 build emits a real
# log; the shapes follow the engine emitters and the N3 contract).
LIVE_PRESENT_A = "LEVELIVE present 12 0 240 1a2b3c4d5e6f7081 8 fedcba9876543210 import=0"
LIVE_PRESENT_B = "LEVELIVE present 13 4294967295 241 0a1b2c3d4e5f6071 0 - import=0"
LIVE_VIEW = (
    "LEVELIVE view 12 0 main -1 7 2560 1440 240 1a2b3c4d5e6f7081 "
    "3f800000 00000000 00000000 00000000 "
    "3f800000 00000000 00000000 00000000 "
    "3f800000 00000000 00000000 00000000 "
    "3f800000 00000000 00000000 00000000"
)

LIVE_OK = log(
    "R5NATIVE requested=renderer_r5_native",
    "R5NATIVE active=renderer_r5_native api=d3d12 mode=hybrid partial=1 d11on12=1 world=static present=direct vendor=10de device=2204 size=2560x1440",
    "R5NATIVE services=load,resources,ui,imgui",
    LIVE_PRESENT_A,
    "R5NATIVE first_present=1",
    LIVE_PRESENT_B,
    "R5AA taa=0 other=0",
    "R5MEM uploads=30 verified=10 tables=10 epochs=10",
    "R5PIPE draws=10 verified=10 psos=1 hits=1",
    "R5NATIVE debug=0 errors=0 warnings=0",
    "R5NATIVE end presents=10 retired=10",
)

# --require-path (live only): exactly one LEVELPATH shutdown line after
# R5PIPE and before R5NATIVE end, canonical unsigned 64-bit decimals.
LEVELPATH_DIRECT = "LEVELPATH disabled=0 unwrap=8 compose=8 direct=2 blank=0"
LEVELPATH_NOIMPORT = "LEVELPATH disabled=1 unwrap=0 compose=0 direct=2 blank=8"

LIVE_PATH_DIRECT_OK = LIVE_OK[:9] + log(LEVELPATH_DIRECT) + LIVE_OK[9:]
LIVE_PATH_NOIMPORT_OK = LIVE_OK[:9] + log(LEVELPATH_NOIMPORT) + LIVE_OK[9:]

# --live-control (r4 only): a genuine -level_live_control R4 log carries
# LEVELIVE view rows between R5START active and R5AA (row shapes from the
# real n3-pilot4 control log).
CONTROL_VIEW_A = (
    "LEVELIVE view 29 4294967295 main -1 1 2560 1440 1 5c28f58f3cc5f22c "
    "3f7a67e1 00000000 be54e6d1 00000000 00000000 3f800000 00000000 00000000 "
    "3e54e6d1 00000000 3f7a67e1 00000000 00000000 00000000 00000000 3f800000"
)
CONTROL_VIEW_B = (
    "LEVELIVE view 30 4294967295 main 15 1 2560 1440 107 8bde2798c311ca59 "
    "3f72254e 00000000 be9e7241 be9e3778 00000000 3f8520bd 00000000 00000000 "
    "3e9d5b16 00000000 3f73d2e7 3f737871 43392a55 417e382d 42b97dd5 42b99f69"
)

CONTROL_OK = R4_OK[:2] + log(CONTROL_VIEW_A, CONTROL_VIEW_B) + R4_OK[2:]

# --opaque-control (N6): r4 --live-control log with exactly one
# "LEVELOPAQUE control=1" marker between R5START active and R5AA, and
# R5AA taa=0 other=0 (reference-only opaque graph, no late passes).
LEVELOPAQUE_OK = "LEVELOPAQUE control=1"


# Validates lines in the given mode and returns the report (synthetic.log).
def run(lines, mode, exit_code=0, debug=False, require_memory=False, require_pipeline=False,
        require_path=None, live_control=False, opaque_control=False):
    report = startup.validate(mode, lines, exit_code, debug, "synthetic.log",
                              require_memory, require_pipeline, require_path, live_control,
                              opaque_control)
    return report


# Replaces the first occurrence of old with new on each line.
def swap(lines, old, new):
    return [line.replace(old, new, 1) if old in line else line for line in lines]


# Drops every line containing the needle.
def drop(lines, needle):
    return [line for line in lines if needle not in line]


OPAQUE_OK = R4_OK[:2] + log(CONTROL_VIEW_A, CONTROL_VIEW_B, LEVELOPAQUE_OK) + \
    swap(R4_OK[2:], "taa=1352", "taa=0")


# Startup logs that must pass each mode's contract.
class PassTests(unittest.TestCase):
    # The R4_OK fixture passes r4 with no errors.
    def test_r4_pass(self):
        report = run(R4_OK, "r4")
        self.assertEqual(report.errors, [])

    # The COMPAT_OK fixture passes compat; debug stays disabled with zero counts.
    def test_compat_pass(self):
        report = run(COMPAT_OK, "compat")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.debug_info, {"enabled": False, "errors": 0, "warnings": 0})

    # Compat warnings (warnings=1 plus a severity-2 line) pass without --debug.
    def test_compat_warnings_pass_without_debug_flag(self):
        lines = swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                     "R5DEBUG enabled=1 errors=0 warnings=1")
        lines = lines[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 heads-up"] + lines[4:]
        report = run(lines, "compat")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.debug_info["warnings"], 1)

    # Markers without timestamp prefixes (raw payload lines) still pass r4.
    def test_raw_synthetic_markers_pass(self):
        raw = [line[line.index("] R5") + 2:] for line in R4_OK]
        self.assertEqual(run(raw, "r4").errors, [])

    # The NATIVE_OK fixture passes native as a partial run.
    def test_native_pass(self):
        report = run(NATIVE_OK, "native")
        self.assertEqual(report.errors, [])
        self.assertTrue(report.partial)
        self.assertFalse(report.to_dict()["native_world_claimed"])

    # Dropping the optional vendor fields from the present line still passes native.
    def test_native_without_optional_vendor_pass(self):
        lines = swap(NATIVE_OK, " present=unwrap vendor=10de device=2204 size=2560x1440",
                     " present=unwrap")
        self.assertEqual(run(lines, "native").errors, [])

    # The native fixture's mandatory shared R5AA line satisfies the R5AA requirement.
    def test_native_shared_r5aa_required_in_fixture(self):
        # NATIVE_OK already carries the mandatory shared R5AA line.
        self.assertEqual(run(NATIVE_OK, "native").errors, [])

    # Native R5NINFO warnings pass without --debug and are counted once.
    def test_native_r5ninfo_warning_pass_without_debug_flag(self):
        lines = swap(NATIVE_OK, "R5NATIVE debug=0 errors=0 warnings=0",
                     "R5NATIVE debug=1 errors=0 warnings=1")
        lines = lines[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=2 id=7 heads-up"] + lines[5:]
        report = run(lines, "native")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["r5ninfo_warnings"], 1)

    # NATIVE_MEM_OK passes with --require-memory; 10 R5MEM epochs are reported.
    def test_native_memory_pass_with_require_memory(self):
        report = run(NATIVE_MEM_OK, "native", require_memory=True)
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["r5mem"]["epochs"], 10)

    # A present R5MEM line passes native even without --require-memory.
    def test_native_memory_pass_without_flag_when_present(self):
        self.assertEqual(run(NATIVE_MEM_OK, "native").errors, [])

    # An M1-era native log without R5MEM passes without the flag.
    def test_m1_native_without_r5mem_passes_without_flag(self):
        # M1 logs predate R5MEM; absence is fine unless --require-memory.
        self.assertEqual(run(NATIVE_OK, "native").errors, [])

    # NATIVE_PIPE_OK passes with --require-pipeline (which also requires memory).
    def test_native_pipeline_pass_with_require_pipeline(self):
        report = run(NATIVE_PIPE_OK, "native", require_pipeline=True)
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["r5pipe"],
                         {"draws": 10, "verified": 10, "psos": 1, "hits": 1})
        # --require-pipeline implies --require-memory in the report.
        self.assertTrue(report.require_pipeline)
        self.assertTrue(report.require_memory)
        data = report.to_dict()
        self.assertTrue(data["require_pipeline"])
        self.assertTrue(data["require_memory"])

    # A present R5PIPE line passes native even without --require-pipeline.
    def test_native_pipeline_pass_without_flag_when_present(self):
        self.assertEqual(run(NATIVE_PIPE_OK, "native").errors, [])

    # An M2-era log without R5PIPE passes without the flag.
    def test_m2_native_without_r5pipe_passes_without_flag(self):
        # M2 logs predate R5PIPE; absence is fine without the flag.
        self.assertEqual(run(NATIVE_MEM_OK, "native").errors, [])


# Live mode: native contract plus LEVELIVE present receipts; memory/pipeline implied.
class LivePassTests(unittest.TestCase):
    # --mode live (N3): same native contract, changed markers, LEVELIVE
    # present receipts required. R5MEM/R5PIPE are implied.
    def test_live_pass(self):
        report = run(LIVE_OK, "live")
        self.assertEqual(report.errors, [])
        self.assertTrue(report.partial)
        self.assertFalse(report.to_dict()["native_world_claimed"])
        self.assertEqual(report.markers["live_presents"], 2)
        self.assertEqual(report.live_present_count, 2)
        self.assertEqual(report.markers["r5aa"], {"taa": 0, "other": 0})

    # Live implies require_memory and require_pipeline, with 10 epochs reported.
    def test_live_implies_memory_and_pipeline(self):
        report = run(LIVE_OK, "live")
        self.assertTrue(report.require_memory)
        self.assertTrue(report.require_pipeline)
        self.assertEqual(report.markers["r5mem"]["epochs"], 10)
        self.assertEqual(report.markers["r5pipe"], {"draws": 10, "verified": 10, "psos": 1, "hits": 1})

    # Live accepts redundant --require-memory/--require-pipeline flags.
    def test_live_accepts_redundant_require_flags(self):
        report = run(LIVE_OK, "live", require_memory=True, require_pipeline=True)
        self.assertEqual(report.errors, [])

    # The first LEVELIVE receipt may precede first_present (emitted inside Present).
    def test_live_first_present_may_follow_first_live_present(self):
        # The engine emits the receipt inside PresentSwapChain before the
        # first-present counter bump, so the first receipt legitimately
        # precedes R5NATIVE first_present=1 (LIVE_OK is shaped that way).
        idx_present = next(i for i, line in enumerate(LIVE_OK) if "LEVELIVE present" in line)
        idx_first = next(i for i, line in enumerate(LIVE_OK) if "first_present" in line)
        self.assertLess(idx_present, idx_first)
        self.assertEqual(run(LIVE_OK, "live").errors, [])

    # A live present with play=UINT32_MAX is valid (unsampled frame marker).
    def test_live_play_uint32_max_is_valid(self):
        # play=UINT32_MAX marks frames outside the sampled play range.
        self.assertIn("4294967295", LIVE_PRESENT_B)
        self.assertEqual(run(LIVE_OK, "live").errors, [])

    # LEVELIVE view rows in live are only counted here, not reconciled (level_live's job).
    def test_live_levelive_view_lines_counted_not_reconciled(self):
        # Per-frame view reconciliation belongs to level_live.py; here the
        # view rows are only counted.
        lines = LIVE_OK[:6] + log(LIVE_VIEW) + LIVE_OK[6:]
        report = run(lines, "live")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["levelive_view_count"], 1)

    # A pip present with zero draws and the FNV-offset digest passes.
    def test_live_pip_zero_draws_with_hash_passes(self):
        # A pip view enqueued with zero draws still hashes (FNV offset basis),
        # so a hex pip digest with pip_draws=0 is well-formed.
        lines = swap(LIVE_OK, "8 fedcba9876543210 import=0", "0 cbf29ce484222325 import=0")
        self.assertEqual(run(lines, "live").errors, [])


# Live logs that must fail with a specific error.
class LiveFailTests(unittest.TestCase):
    # Runs the validator expecting an error containing the needle.
    def assertFails(self, lines, mode, needle, **kw):
        report = run(lines, mode, **kw)
        self.assertTrue(any(needle in e for e in report.errors),
                        f"expected {needle!r} in {report.errors}")

    # Dropping every LEVELIVE present fails with missing LEVELIVE present.
    def test_live_missing_present_rejected(self):
        self.assertFails(drop(LIVE_OK, "LEVELIVE present"), "live", "missing LEVELIVE present")

    # A present line embedded after other text does not count as a marker.
    def test_live_embedded_present_is_not_a_marker(self):
        # A receipt only counts at the start of the message part, like any
        # other marker; embedded text cannot satisfy the requirement.
        lines = drop(LIVE_OK, "LEVELIVE present") + [
            "[13.12.26 13:42:48.393] [13036] note: " + LIVE_PRESENT_A
        ]
        self.assertFails(lines, "live", "missing LEVELIVE present")

    # import=0 changed to import=1 fails with malformed LEVELIVE present.
    def test_live_malformed_import_rejected(self):
        lines = swap(LIVE_OK, "import=0", "import=1")
        self.assertFails(lines, "live", "malformed LEVELIVE present")

    # A non-canonical present count (012) fails as malformed.
    def test_live_non_canonical_number_rejected(self):
        lines = swap(LIVE_OK, "present 12 0", "present 012 0")
        self.assertFails(lines, "live", "malformed LEVELIVE present")

    # A present play of 4294967296 fails out of uint32 range.
    def test_live_out_of_range_play_rejected(self):
        lines = swap(LIVE_OK, "present 13 4294967295", "present 13 4294967296")
        self.assertFails(lines, "live", "out of uint32 range")

    # An uppercase present digest fails as malformed.
    def test_live_uppercase_digest_rejected(self):
        lines = swap(LIVE_OK, "1a2b3c4d5e6f7081", "1A2B3C4D5E6F7081")
        self.assertFails(lines, "live", "malformed LEVELIVE present")

    # A dash pip digest with nonzero pip_draws fails (dash means absent pip).
    def test_live_dash_pip_digest_with_nonzero_pip_draws_rejected(self):
        # "-" is only emitted for an absent pip (pip_draws=0).
        lines = swap(LIVE_OK, "8 fedcba9876543210 import=0", "8 - import=0")
        self.assertFails(lines, "live", "pip digest '-' requires pip_draws=0")

    # Two presents for dev 12 fail with duplicate LEVELIVE present dev=12.
    def test_live_duplicate_dev_rejected(self):
        lines = swap(LIVE_OK, "present 13 4294967295", "present 12 4294967295")
        self.assertFails(lines, "live", "duplicate LEVELIVE present dev=12")

    # An inserted LEVELIVE error line fails with LEVELIVE error on line.
    def test_live_error_line_rejected(self):
        lines = LIVE_OK[:3] + log("LEVELIVE error enqueue_failed") + LIVE_OK[3:]
        self.assertFails(lines, "live", "LEVELIVE error on line")

    # An inserted LEVELIVE garbage line fails with unknown LEVELIVE line.
    def test_live_unknown_levelive_kind_rejected(self):
        lines = LIVE_OK[:3] + log("LEVELIVE garbage 1 2 3") + LIVE_OK[3:]
        self.assertFails(lines, "live", "unknown LEVELIVE line")

    # A present moved after R5NATIVE end fails with must come before R5NATIVE end.
    def test_live_present_after_end_rejected(self):
        lines = drop(LIVE_OK, LIVE_PRESENT_B) + [LIVE_OK[5]]
        self.assertFails(lines, "live", "must come before R5NATIVE end")

    # A present moved before R5NATIVE active fails with must come after active.
    def test_live_present_before_active_rejected(self):
        lines = [LIVE_OK[0], LIVE_OK[3], LIVE_OK[1]] + LIVE_OK[2:3] + LIVE_OK[4:]
        self.assertFails(lines, "live", "must come after R5NATIVE active")

    # End presents=1 against the receipts fails with exceeds R5NATIVE end.
    def test_live_presents_exceeding_end_presents_rejected(self):
        lines = swap(LIVE_OK, "presents=10 retired=10", "presents=1 retired=1")
        self.assertFails(lines, "live", "exceeds R5NATIVE end")

    # R5AA taa=9 in live fails with must be 0 in live mode.
    def test_live_r5aa_taa_nonzero_rejected(self):
        lines = swap(LIVE_OK, "R5AA taa=0 other=0", "R5AA taa=9 other=0")
        self.assertFails(lines, "live", "must be 0 in live mode")

    # The native active line (world=r4) does not satisfy live's active marker.
    def test_live_native_active_line_rejected(self):
        # The native (non-live) active line does not satisfy live.
        lines = swap(LIVE_OK, "world=static present=direct", "world=r4 present=unwrap")
        self.assertFails(lines, "live", "active marker mismatch")

    # world=native in live fails with native world.
    def test_live_world_native_claim_rejected(self):
        lines = swap(LIVE_OK, "world=static", "world=native")
        self.assertFails(lines, "live", "native world")

    # Adding world to the live services list fails the services marker.
    def test_live_services_with_world_rejected(self):
        lines = swap(LIVE_OK, "services=load,resources,ui,imgui",
                     "services=load,resources,world,ui,imgui")
        self.assertFails(lines, "live", "services marker mismatch")

    # Dropping R5MEM in live fails with missing R5MEM.
    def test_live_missing_r5mem_rejected(self):
        self.assertFails(drop(LIVE_OK, "R5MEM"), "live", "missing R5MEM")

    # Dropping R5PIPE in live fails with missing R5PIPE.
    def test_live_missing_r5pipe_rejected(self):
        self.assertFails(drop(LIVE_OK, "R5PIPE"), "live", "missing R5PIPE")

    # A LEVELIVE present inserted into a native log fails mixed mode: LEVELIVE.
    def test_native_log_with_levelive_mixed(self):
        lines = NATIVE_OK[:4] + log(LIVE_PRESENT_A) + NATIVE_OK[4:]
        self.assertFails(lines, "native", "mixed mode: LEVELIVE")

    # A LEVELIVE present appended to a compat log fails mixed mode: LEVELIVE.
    def test_compat_log_with_levelive_mixed(self):
        lines = COMPAT_OK + log(LIVE_PRESENT_A)
        self.assertFails(lines, "compat", "mixed mode: LEVELIVE")

    # A LEVELIVE present appended to an r4 log fails mixed mode: LEVELIVE.
    def test_r4_log_with_levelive_mixed(self):
        lines = R4_OK + log(LIVE_PRESENT_A)
        self.assertFails(lines, "r4", "mixed mode: LEVELIVE")

    # An R5START line inserted into a live log fails mixed mode.
    def test_live_with_r5start_mixed(self):
        lines = LIVE_OK[:1] + log("R5START requested=renderer_r5_native") + LIVE_OK[1:]
        self.assertFails(lines, "live", "mixed mode")


# --require-path in live: one LEVELPATH line, disabled matching the flag.
class RequirePathPassTests(unittest.TestCase):
    # --require-path direct|no-import (live only): exactly one LEVELPATH
    # line, disabled matching the flag; validated whenever present.
    def test_live_levelpath_direct_passes_without_flag(self):
        report = run(LIVE_PATH_DIRECT_OK, "live")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["levelpath"],
                         {"disabled": 0, "unwrap": 8, "compose": 8, "direct": 2, "blank": 0})

    # A no-import LEVELPATH passes live without --require-path (disabled=1).
    def test_live_levelpath_noimport_passes_without_flag(self):
        report = run(LIVE_PATH_NOIMPORT_OK, "live")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.markers["levelpath"]["disabled"], 1)

    # --require-path direct passes with the direct LEVELPATH fixture.
    def test_require_path_direct_passes(self):
        report = run(LIVE_PATH_DIRECT_OK, "live", require_path="direct")
        self.assertEqual(report.errors, [])
        self.assertEqual(report.require_path, "direct")
        self.assertEqual(report.to_dict()["require_path"], "direct")

    # --require-path no-import passes with the no-import LEVELPATH fixture.
    def test_require_path_noimport_passes(self):
        report = run(LIVE_PATH_NOIMPORT_OK, "live", require_path="no-import")
        self.assertEqual(report.errors, [])

    # A LEVELPATH after R5PIPE and before R5NATIVE end is at a valid position.
    def test_levelpath_between_debug_and_end_is_valid(self):
        # Position is pinned after R5PIPE and before R5NATIVE end only.
        lines = LIVE_OK[:10] + log(LEVELPATH_DIRECT) + LIVE_OK[10:]
        self.assertEqual(run(lines, "live", require_path="direct").errors, [])


# LEVELPATH requirement failures in live and other modes.
class RequirePathFailTests(unittest.TestCase):
    # Runs the validator expecting an error containing the needle.
    def assertFails(self, lines, mode, needle, **kw):
        report = run(lines, mode, **kw)
        self.assertTrue(any(needle in e for e in report.errors),
                        f"expected {needle!r} in {report.errors}")

    # --require-path direct with no LEVELPATH fails missing LEVELPATH line.
    def test_require_path_missing_levelpath_rejected(self):
        self.assertFails(LIVE_OK, "live", "missing LEVELPATH line", require_path="direct")

    # A no-import path under --require-path direct fails the disabled=0 requirement.
    def test_require_path_disabled_mismatch_rejected(self):
        self.assertFails(LIVE_PATH_NOIMPORT_OK, "live",
                         "--require-path direct requires LEVELPATH disabled=0",
                         require_path="direct")
        self.assertFails(LIVE_PATH_DIRECT_OK, "live",
                         "--require-path no-import requires LEVELPATH disabled=1",
                         require_path="no-import")

    # --require-path direct in native fails: only applicable to live.
    def test_require_path_not_applicable_to_native(self):
        self.assertFails(NATIVE_PIPE_OK, "native", "--require-path is only applicable to live",
                         require_path="direct")

    # --require-path no-import in compat fails: only applicable to live.
    def test_require_path_not_applicable_to_compat(self):
        self.assertFails(COMPAT_OK, "compat", "only applicable to live", require_path="no-import")

    # --require-path direct in r4 fails: only applicable to live.
    def test_require_path_not_applicable_to_r4(self):
        self.assertFails(R4_OK, "r4", "only applicable to live", require_path="direct")

    # A LEVELPATH line in native fails mixed mode: LEVELPATH.
    def test_levelpath_in_native_rejected(self):
        lines = NATIVE_PIPE_OK + log(LEVELPATH_NOIMPORT)
        self.assertFails(lines, "native", "mixed mode: LEVELPATH")

    # A LEVELPATH line in compat fails mixed mode: LEVELPATH.
    def test_levelpath_in_compat_rejected(self):
        lines = COMPAT_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "compat", "mixed mode: LEVELPATH")

    # A LEVELPATH line in r4 fails mixed mode: LEVELPATH.
    def test_levelpath_in_r4_rejected(self):
        lines = R4_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "r4", "mixed mode: LEVELPATH")

    # A second LEVELPATH marker fails with duplicate LEVELPATH marker.
    def test_levelpath_duplicate_rejected(self):
        lines = LIVE_PATH_DIRECT_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "live", "duplicate LEVELPATH marker")

    # unwrap=08 (leading zero) fails with malformed LEVELPATH line.
    def test_levelpath_malformed_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "unwrap=8", "unwrap=08")
        self.assertFails(lines, "live", "malformed LEVELPATH line")

    # blank=-1 fails with malformed LEVELPATH line.
    def test_levelpath_negative_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "blank=0", "blank=-1")
        self.assertFails(lines, "live", "malformed LEVELPATH line")

    # Trailing text after the LEVELPATH fields fails as malformed.
    def test_levelpath_trailing_text_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, LEVELPATH_DIRECT, LEVELPATH_DIRECT + " note")
        self.assertFails(lines, "live", "malformed LEVELPATH line")

    # unwrap past uint64 (18446744073709551616) fails out of uint64 range.
    def test_levelpath_out_of_uint64_range_rejected(self):
        lines = swap(LIVE_PATH_NOIMPORT_OK, "unwrap=0", "unwrap=18446744073709551616")
        self.assertFails(lines, "live", "out of uint64 range")

    # direct=0 fails with direct=0 is not positive.
    def test_levelpath_zero_direct_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "direct=2", "direct=0")
        self.assertFails(lines, "live", "direct=0 is not positive")

    # direct=3 against 2 receipts fails the receipt-count match.
    def test_levelpath_direct_not_receipt_count_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "direct=2", "direct=3")
        self.assertFails(lines, "live", "does not match the LEVELIVE present receipt count 2")

    # blank=1 with disabled=0 fails (blank must be 0).
    def test_levelpath_direct_blank_nonzero_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "blank=0", "blank=1")
        self.assertFails(lines, "live", "blank=1 must be 0 with disabled=0")

    # unwrap=7 against compose=8 fails the unwrap/compose match.
    def test_levelpath_direct_unwrap_not_compose_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "unwrap=8", "unwrap=7")
        self.assertFails(lines, "live", "unwrap=7 != compose=8 with disabled=0")

    # compose=7 against presents=10 fails the presents sum.
    def test_levelpath_direct_sum_not_presents_rejected(self):
        lines = swap(LIVE_PATH_DIRECT_OK, "compose=8", "compose=7")
        self.assertFails(lines, "live", "+ compose=7 != R5NATIVE end presents=10")

    # unwrap=1 with disabled=1 fails (unwrap must be 0).
    def test_levelpath_noimport_unwrap_nonzero_rejected(self):
        lines = swap(LIVE_PATH_NOIMPORT_OK, "unwrap=0", "unwrap=1")
        self.assertFails(lines, "live", "unwrap=1 must be 0 with disabled=1")

    # compose=1 with disabled=1 fails (compose must be 0).
    def test_levelpath_noimport_compose_nonzero_rejected(self):
        lines = swap(LIVE_PATH_NOIMPORT_OK, "compose=0", "compose=1")
        self.assertFails(lines, "live", "compose=1 must be 0 with disabled=1")

    # blank=7 against presents=10 fails the presents sum.
    def test_levelpath_noimport_sum_not_presents_rejected(self):
        lines = swap(LIVE_PATH_NOIMPORT_OK, "blank=8", "blank=7")
        self.assertFails(lines, "live", "+ blank=7 != R5NATIVE end presents=10")

    # A LEVELPATH before R5PIPE fails with must come after R5PIPE.
    def test_levelpath_before_r5pipe_rejected(self):
        lines = LIVE_PATH_DIRECT_OK[:8] + log(LEVELPATH_DIRECT) + LIVE_PATH_DIRECT_OK[8:]
        self.assertFails(lines, "live", "must come after R5PIPE")

    # A LEVELPATH after R5NATIVE end fails with must come before end.
    def test_levelpath_after_end_rejected(self):
        lines = LIVE_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "live", "must come before R5NATIVE end")

    # A LEVELPATH with R5PIPE dropped fails: requires an R5PIPE marker before it.
    def test_levelpath_without_r5pipe_rejected(self):
        lines = drop(LIVE_PATH_DIRECT_OK, "R5PIPE")
        self.assertFails(lines, "live", "requires an R5PIPE marker before it")


# --live-control in r4: genuine LEVELIVE view rows, strict without the flag.
class LiveControlTests(unittest.TestCase):
    # --live-control (r4 only): genuine LEVELIVE view rows in a
    # -level_live_control R4 log; old strict behaviour without the flag.
    def assertFails(self, lines, mode, needle, **kw):
        report = run(lines, mode, **kw)
        self.assertTrue(any(needle in e for e in report.errors),
                        f"expected {needle!r} in {report.errors}")

    # The CONTROL_OK fixture passes r4 --live-control with 2 view rows.
    def test_r4_control_pass(self):
        report = run(CONTROL_OK, "r4", live_control=True)
        self.assertEqual(report.errors, [])
        self.assertTrue(report.live_control)
        self.assertFalse(report.partial)
        self.assertEqual(report.markers["levelive_view_count"], 2)
        data = report.to_dict()
        self.assertTrue(data["live_control"])
        self.assertEqual(data["markers"]["levelive_view_count"], 2)

    # The control log without --live-control fails mixed mode: LEVELIVE.
    def test_r4_control_without_flag_mixed(self):
        self.assertFails(CONTROL_OK, "r4", "mixed mode: LEVELIVE")

    # --live-control on plain R4 fails with missing LEVELIVE view line.
    def test_r4_control_requires_at_least_one_view(self):
        self.assertFails(R4_OK, "r4", "missing LEVELIVE view line", live_control=True)

    # A control view before R5START active fails with must come after active.
    def test_r4_control_view_before_active_rejected(self):
        lines = [CONTROL_OK[0]] + CONTROL_OK[2:4] + [CONTROL_OK[1]] + CONTROL_OK[4:]
        self.assertFails(lines, "r4", "must come after R5START active", live_control=True)

    # Control views after R5AA fail with must come before R5AA.
    def test_r4_control_view_after_r5aa_rejected(self):
        lines = CONTROL_OK[:2] + CONTROL_OK[4:] + CONTROL_OK[2:4]
        self.assertFails(lines, "r4", "must come before R5AA", live_control=True)

    # A LEVELIVE present in a control log fails mixed mode: LEVELIVE present.
    def test_r4_control_present_line_rejected(self):
        lines = CONTROL_OK[:4] + log(LIVE_PRESENT_A) + CONTROL_OK[4:]
        self.assertFails(lines, "r4", "mixed mode: LEVELIVE present", live_control=True)

    # A LEVELIVE error line in a control log fails mixed mode: LEVELIVE error.
    def test_r4_control_error_line_rejected(self):
        lines = CONTROL_OK[:4] + log("LEVELIVE error enqueue_failed") + CONTROL_OK[4:]
        self.assertFails(lines, "r4", "mixed mode: LEVELIVE error", live_control=True)

    # A LEVELIVE garbage line in a control log fails mixed mode: unknown LEVELIVE.
    def test_r4_control_unknown_kind_rejected(self):
        lines = CONTROL_OK[:4] + log("LEVELIVE garbage 1 2 3") + CONTROL_OK[4:]
        self.assertFails(lines, "r4", "mixed mode: unknown LEVELIVE", live_control=True)

    # A LEVELPATH line in a control log fails mixed mode: LEVELPATH.
    def test_r4_control_levelpath_rejected(self):
        lines = CONTROL_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "r4", "mixed mode: LEVELPATH", live_control=True)

    # --live-control in live fails: only applicable to r4.
    def test_live_control_not_applicable_to_live(self):
        self.assertFails(LIVE_OK, "live", "--live-control is only applicable to r4", live_control=True)

    # --live-control in compat fails: only applicable to r4.
    def test_live_control_not_applicable_to_compat(self):
        self.assertFails(COMPAT_OK, "compat", "only applicable to r4", live_control=True)


# --opaque-control: r4 --live-control only, one LEVELOPAQUE between active and R5AA.
class OpaqueControlTests(unittest.TestCase):
    # --opaque-control (N6): r4 --live-control only; exactly one
    # LEVELOPAQUE control=1 between R5START active and R5AA, R5AA taa=0
    # other=0; all other --live-control gates kept; separate partial label.
    def assertFails(self, lines, mode, needle, **kw):
        report = run(lines, mode, **kw)
        self.assertTrue(any(needle in e for e in report.errors),
                        f"expected {needle!r} in {report.errors}")

    # The OPAQUE_OK fixture passes with both control flags and stays partial.
    def test_opaque_control_pass(self):
        report = run(OPAQUE_OK, "r4", live_control=True, opaque_control=True)
        self.assertEqual(report.errors, [])
        self.assertTrue(report.opaque_control)
        self.assertTrue(report.live_control)
        self.assertTrue(report.partial)
        self.assertFalse(report.to_dict()["native_world_claimed"])
        self.assertEqual(report.markers["levelopaque"], {"control": 1})
        self.assertEqual(report.markers["levelive_view_count"], 2)
        self.assertEqual(report.markers["r5aa"], {"taa": 0, "other": 0})
        data = report.to_dict()
        self.assertTrue(data["opaque_control"])
        self.assertTrue(data["partial"])

    # --opaque-control without --live-control fails its applicability error.
    def test_opaque_control_requires_live_control(self):
        self.assertFails(OPAQUE_OK, "r4", "--opaque-control requires --mode r4 --live-control",
                         opaque_control=True)

    # --opaque-control in live fails its applicability error.
    def test_opaque_control_not_applicable_to_live(self):
        self.assertFails(LIVE_OK, "live", "--opaque-control requires --mode r4 --live-control",
                         live_control=True, opaque_control=True)

    # --opaque-control in compat fails its applicability error.
    def test_opaque_control_not_applicable_to_compat(self):
        self.assertFails(COMPAT_OK, "compat", "--opaque-control requires --mode r4 --live-control",
                         opaque_control=True)

    # --opaque-control in native fails its applicability error.
    def test_opaque_control_not_applicable_to_native(self):
        self.assertFails(NATIVE_OK, "native", "--opaque-control requires --mode r4 --live-control",
                         opaque_control=True)

    # A LEVELOPAQUE marker in plain r4 fails as unrequested.
    def test_levelopaque_in_plain_r4_unrequested(self):
        self.assertFails(OPAQUE_OK, "r4", "unrequested LEVELOPAQUE marker")

    # A LEVELOPAQUE marker under --live-control alone fails as unrequested.
    def test_levelopaque_in_live_control_without_opaque_flag_unrequested(self):
        # Old full --live-control without --opaque-control must fail.
        self.assertFails(OPAQUE_OK, "r4", "unrequested LEVELOPAQUE marker", live_control=True)

    # A LEVELOPAQUE marker appended to a live log fails mixed mode.
    def test_levelopaque_in_live_mixed(self):
        lines = LIVE_OK + log(LEVELOPAQUE_OK)
        self.assertFails(lines, "live", "mixed mode: LEVELOPAQUE")

    # A LEVELOPAQUE marker appended to a compat log fails mixed mode.
    def test_levelopaque_in_compat_mixed(self):
        lines = COMPAT_OK + log(LEVELOPAQUE_OK)
        self.assertFails(lines, "compat", "mixed mode: LEVELOPAQUE")

    # A LEVELOPAQUE marker appended to a native log fails mixed mode.
    def test_levelopaque_in_native_mixed(self):
        lines = NATIVE_OK + log(LEVELOPAQUE_OK)
        self.assertFails(lines, "native", "mixed mode: LEVELOPAQUE")

    # Opaque required but the marker dropped fails missing LEVELOPAQUE control=1.
    def test_opaque_missing_marker_rejected(self):
        self.assertFails(CONTROL_OK, "r4", "missing LEVELOPAQUE control=1",
                         live_control=True, opaque_control=True)

    # A second LEVELOPAQUE marker fails with duplicate LEVELOPAQUE marker.
    def test_opaque_duplicate_marker_rejected(self):
        lines = OPAQUE_OK[:4] + log(LEVELOPAQUE_OK) + OPAQUE_OK[4:]
        self.assertFails(lines, "r4", "duplicate LEVELOPAQUE marker",
                         live_control=True, opaque_control=True)

    # control=0 fails with malformed LEVELOPAQUE marker.
    def test_opaque_malformed_control0_rejected(self):
        lines = swap(OPAQUE_OK, "LEVELOPAQUE control=1", "LEVELOPAQUE control=0")
        self.assertFails(lines, "r4", "malformed LEVELOPAQUE marker",
                         live_control=True, opaque_control=True)

    # Trailing text after the LEVELOPAQUE marker fails as malformed.
    def test_opaque_malformed_trailing_text_rejected(self):
        lines = swap(OPAQUE_OK, LEVELOPAQUE_OK, LEVELOPAQUE_OK + " note")
        self.assertFails(lines, "r4", "malformed LEVELOPAQUE marker",
                         live_control=True, opaque_control=True)

    # The opaque marker before R5START active fails with must come after active.
    def test_opaque_marker_before_active_rejected(self):
        lines = [OPAQUE_OK[0], OPAQUE_OK[3], OPAQUE_OK[1], OPAQUE_OK[2]] + OPAQUE_OK[4:]
        self.assertFails(lines, "r4", "must come after R5START active",
                         live_control=True, opaque_control=True)

    # The opaque marker after R5AA fails with must come before R5AA.
    def test_opaque_marker_after_r5aa_rejected(self):
        lines = OPAQUE_OK[:4] + OPAQUE_OK[5:] + [OPAQUE_OK[4]]
        self.assertFails(lines, "r4", "must come before R5AA",
                         live_control=True, opaque_control=True)

    # taa=9 under --opaque-control fails (TAA must be 0).
    def test_opaque_nonzero_taa_rejected(self):
        lines = swap(OPAQUE_OK, "taa=0 other=0", "taa=9 other=0")
        self.assertFails(lines, "r4", "must be 0 with --opaque-control",
                         live_control=True, opaque_control=True)

    # other=1 under --opaque-control fails (other must be 0).
    def test_opaque_nonzero_other_aa_rejected(self):
        lines = swap(OPAQUE_OK, "taa=0 other=0", "taa=0 other=1")
        self.assertFails(lines, "r4", "must be 0 for this TAA profile",
                         live_control=True, opaque_control=True)

    # Opaque without any LEVELIVE view still fails missing LEVELIVE view line.
    def test_opaque_still_requires_levelive_view(self):
        lines = R4_OK[:2] + log(LEVELOPAQUE_OK) + swap(R4_OK[2:], "taa=1352", "taa=0")
        self.assertFails(lines, "r4", "missing LEVELIVE view line",
                         live_control=True, opaque_control=True)

    # Opaque still rejects a LEVELIVE present line as mixed mode.
    def test_opaque_still_rejects_levelive_present(self):
        lines = OPAQUE_OK[:4] + log(LIVE_PRESENT_A) + OPAQUE_OK[4:]
        self.assertFails(lines, "r4", "mixed mode: LEVELIVE present",
                         live_control=True, opaque_control=True)

    # Opaque still rejects a LEVELPATH line as mixed mode.
    def test_opaque_still_rejects_levelpath(self):
        lines = OPAQUE_OK + log(LEVELPATH_DIRECT)
        self.assertFails(lines, "r4", "mixed mode: LEVELPATH",
                         live_control=True, opaque_control=True)

    # Full r4 without --opaque-control keeps its positive-TAA requirement.
    def test_full_r4_positive_taa_preserved_without_opaque_flag(self):
        # The old positive-TAA requirement for full R4 is unchanged.
        self.assertEqual(run(R4_OK, "r4").errors, [])
        lines = swap(R4_OK, "taa=1352 other=0", "taa=0 other=0")
        self.assertFails(lines, "r4", "taa=0 is not positive")


# Cross-mode marker, ordering and requirement failures.
class FailTests(unittest.TestCase):
    # Runs the validator expecting an error containing the needle.
    def assertFails(self, lines, mode, needle, **kw):
        report = run(lines, mode, **kw)
        self.assertTrue(any(needle in e for e in report.errors),
                        f"expected {needle!r} in {report.errors}")

    # A nonzero process exit code (3) is reported as an error.
    def test_nonzero_exit_code(self):
        self.assertFails(R4_OK, "r4", "exit code", exit_code=3)

    # Dropping requested= fails with missing R5START requested.
    def test_missing_requested(self):
        self.assertFails(drop(R4_OK, "requested="), "r4", "missing R5START requested")

    # requested=renderer_r5 in r4 fails requested marker mismatch.
    def test_requested_mismatch(self):
        lines = swap(R4_OK, "requested=renderer_r4", "requested=renderer_r5")
        self.assertFails(lines, "r4", "requested marker mismatch")

    # An r4-shaped active line in compat fails active marker mismatch.
    def test_active_mismatch(self):
        lines = swap(COMPAT_OK, "active=renderer_r5 d3d12 11on12", "active=renderer_r4 d3d11")
        # fix the rest of the line back to a well-formed r4 active line
        lines = swap(lines, "vendor=10de", "vendor=10de")
        self.assertFails(lines, "compat", "active marker mismatch")

    # A duplicated active line fails with duplicate active.
    def test_duplicate_active(self):
        lines = R4_OK[:2] + [R4_OK[1]] + R4_OK[2:]
        self.assertFails(lines, "r4", "duplicate active")

    # A duplicated requested line fails duplicate R5START requested.
    def test_duplicate_requested(self):
        lines = [R4_OK[0]] + R4_OK
        self.assertFails(lines, "r4", "duplicate R5START requested")

    # An R5DEBUG line in r4 fails mixed mode.
    def test_r4_with_compat_markers_mixed(self):
        lines = R4_OK + ["[x] R5DEBUG enabled=0 errors=0 warnings=0"]
        self.assertFails(lines, "r4", "mixed mode")

    # An R5NATIVE line in r4 fails mixed mode.
    def test_r4_with_native_marker_mixed(self):
        lines = R4_OK + ["[x] R5NATIVE requested=renderer_r5_native"]
        self.assertFails(lines, "r4", "mixed mode")

    # An R5NATIVE end line in compat fails mixed mode.
    def test_compat_with_native_marker_mixed(self):
        lines = COMPAT_OK + ["[x] R5NATIVE end presents=9 retired=9"]
        self.assertFails(lines, "compat", "mixed mode")

    # An R5START line before a native log fails mixed mode.
    def test_native_with_r5start_mixed(self):
        lines = ["[x] R5START requested=renderer_r5"] + NATIVE_OK
        self.assertFails(lines, "native", "mixed mode")

    # An R5PRESENT line in native fails mixed mode.
    def test_native_with_r5present_mixed(self):
        lines = NATIVE_OK + ["[x] R5PRESENT first d3d12"]
        self.assertFails(lines, "native", "mixed mode")

    # An inserted R5YARD line fails with yard marker.
    def test_yard_marker_rejected(self):
        lines = COMPAT_OK[:2] + ["[x] R5YARD active=1 frame=3"] + COMPAT_OK[2:]
        self.assertFails(lines, "compat", "yard marker")

    # An appended FATAL text line fails with fatal error text.
    def test_fatal_text_rejected(self):
        lines = R4_OK + ["[x] FATAL: something broke"]
        self.assertFails(lines, "r4", "fatal error text")

    # Dropping R5PRESENT in compat fails missing R5PRESENT.
    def test_compat_missing_first_present(self):
        self.assertFails(drop(COMPAT_OK, "R5PRESENT"), "compat", "missing R5PRESENT")

    # Dropping R5DEBUG in compat fails missing R5DEBUG.
    def test_compat_missing_debug(self):
        self.assertFails(drop(COMPAT_OK, "R5DEBUG"), "compat", "missing R5DEBUG")

    # Dropping R5END in compat fails missing R5END.
    def test_compat_missing_end(self):
        self.assertFails(drop(COMPAT_OK, "R5END"), "compat", "missing R5END")

    # R5END retired=0 fails (retired must be positive).
    def test_compat_zero_retired(self):
        lines = swap(COMPAT_OK, "R5END retired=1921", "R5END retired=0")
        self.assertFails(lines, "compat", "not positive")

    # R5DEBUG errors=2 fails: errors always fail.
    def test_compat_errors_always_fail(self):
        lines = swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                     "R5DEBUG enabled=1 errors=2 warnings=0")
        self.assertFails(lines, "compat", "errors always fail")

    # Warnings=4 with --debug fails: warnings fail under the flag.
    def test_compat_warnings_fail_with_debug_flag(self):
        lines = swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                     "R5DEBUG enabled=1 errors=0 warnings=4")
        self.assertFails(lines, "compat", "warnings fail", debug=True)

    # The disabled-debug compat fixture under --debug fails enabled=0 with --debug.
    def test_disabled_debug_fails_with_debug_flag(self):
        self.assertFails(COMPAT_OK, "compat", "enabled=0 with --debug", debug=True)

    # SDK 10.0.26100.0 D3D12_MESSAGE_SEVERITY: CORRUPTION=0 ERROR=1 WARNING=2
    # INFO=3 MESSAGE=4. R5INFO is emitted only for severity <= 2.
    def test_r5info_corruption_severity0_is_diagnostic_fault(self):
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=0 id=1 boom"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "diagnostic fault")

    # A severity-1 R5INFO line is a diagnostic fault even when the summary says 0.
    def test_r5info_error_severity1_is_diagnostic_fault_even_if_summary_lies(self):
        # Summary says errors=0/warnings=0, actual line is severity=1 (ERROR).
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=1 id=42 boom"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "diagnostic fault")

    # A severity-2 R5INFO line passes compat without --debug.
    def test_r5info_warning_severity2_ok_without_debug_flag(self):
        lines = swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                     "R5DEBUG enabled=1 errors=0 warnings=1")
        lines = lines[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 heads-up"] + lines[4:]
        self.assertEqual(run(lines, "compat").errors, [])

    # R5INFO severity=3 fails with unknown R5INFO severity.
    def test_r5info_unknown_severity3_rejected(self):
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=3 id=1 note"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "unknown R5INFO severity")

    # R5INFO severity=99 fails with unknown R5INFO severity.
    def test_r5info_unknown_severity99_rejected(self):
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=99 id=1 note"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "unknown R5INFO severity")

    # One warning line against a warnings=0 summary fails the count match.
    def test_r5info_warning_count_must_match_summary(self):
        # One actual WARNING line but summary lies warnings=0.
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 heads-up"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "does not match actual R5INFO warning count")

    # A warnings=4 summary over one warning line fails the count match.
    def test_r5info_warning_count_overstated_summary_rejected(self):
        lines = swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                     "R5DEBUG enabled=1 errors=0 warnings=4")
        lines = lines[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 heads-up"] + lines[4:]
        self.assertFails(lines, "compat", "does not match actual R5INFO warning count")

    # A real warning line fails under --debug even when the summary hides it.
    def test_r5info_warning_fails_with_debug_flag_even_if_summary_lies(self):
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 heads-up"] + COMPAT_OK[4:]
        # enabled=1 so only the actual-warning and reconciliation rules fire.
        lines = swap(lines, "R5DEBUG enabled=0", "R5DEBUG enabled=1")
        self.assertFails(lines, "compat", "warnings fail", debug=True)

    # A native warnings=2 summary with no R5NINFO lines fails the count match.
    def test_native_warning_summary_without_r5ninfo_rejected(self):
        lines = swap(NATIVE_OK, "R5NATIVE debug=0 errors=0 warnings=0",
                     "R5NATIVE debug=1 errors=0 warnings=2")
        self.assertFails(lines, "native", "does not match actual R5NINFO warning count")

    # Native diagnostics use the R5NINFO prefix (engine dx10HW.cpp); the
    # compat R5INFO prefix in a native log is mixed-mode, and vice versa.
    def test_r5ninfo_error_severity1_is_diagnostic_fault_even_if_summary_lies(self):
        lines = NATIVE_OK[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=1 id=42 boom"] + NATIVE_OK[5:]
        self.assertFails(lines, "native", "diagnostic fault")

    # R5NINFO severity=0 (corruption) is a diagnostic fault in native.
    def test_r5ninfo_corruption_severity0_is_diagnostic_fault(self):
        lines = NATIVE_OK[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=0 id=1 boom"] + NATIVE_OK[5:]
        self.assertFails(lines, "native", "diagnostic fault")

    # R5NINFO severity=3 in native fails with unknown R5NINFO severity.
    def test_r5ninfo_unknown_severity3_rejected(self):
        lines = NATIVE_OK[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=3 id=1 note"] + NATIVE_OK[5:]
        self.assertFails(lines, "native", "unknown R5NINFO severity")

    # A native R5NINFO warning fails under --debug even if the summary lies.
    def test_r5ninfo_warning_fails_with_debug_flag_even_if_summary_lies(self):
        lines = swap(NATIVE_OK, "R5NATIVE debug=0", "R5NATIVE debug=1")
        lines = lines[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=2 id=7 heads-up"] + lines[5:]
        self.assertFails(lines, "native", "warnings fail", debug=True)

    # An R5NINFO line after the native debug summary fails (after R5NATIVE debug).
    def test_r5ninfo_after_native_debug_rejected(self):
        lines = swap(NATIVE_OK, "R5NATIVE debug=0 errors=0 warnings=0",
                     "R5NATIVE debug=1 errors=0 warnings=1")
        lines = lines + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=2 id=7 late"]
        self.assertFails(lines, "native", "after R5NATIVE debug")

    # R5NINFO severity=x fails with malformed R5NINFO.
    def test_malformed_r5ninfo_rejected(self):
        lines = NATIVE_OK[:5] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=x id=1 boom"] + NATIVE_OK[5:]
        self.assertFails(lines, "native", "malformed R5NINFO")

    # An R5INFO (compat prefix) line in native fails mixed mode.
    def test_native_with_r5info_mixed(self):
        lines = NATIVE_OK[:5] + ["[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 wrong-prefix"] + \
            swap(NATIVE_OK[5:], "R5NATIVE debug=0 errors=0 warnings=0",
                 "R5NATIVE debug=1 errors=0 warnings=1")
        self.assertFails(lines, "native", "mixed mode")

    # An R5NINFO line in compat fails mixed mode.
    def test_compat_with_r5ninfo_mixed(self):
        lines = COMPAT_OK[:4] + ["[13.12.26 13:42:48.393] [13036] R5NINFO severity=2 id=7 wrong-prefix"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "mixed mode")

    # An R5NINFO line in r4 fails mixed mode.
    def test_r4_with_r5ninfo_mixed(self):
        lines = R4_OK + ["[x] R5NINFO severity=2 id=7 nope"]
        self.assertFails(lines, "r4", "mixed mode")

    # R5MEM (M2): exactly one, after R5AA, before R5NATIVE end.
    def test_require_memory_missing_rejected(self):
        self.assertFails(NATIVE_OK, "native", "missing R5MEM", require_memory=True)

    # R5MEM plus --require-memory in compat fails: only applicable to native.
    def test_require_memory_not_applicable_to_compat(self):
        lines = COMPAT_OK[:4] + ["[x] R5MEM uploads=30 verified=10 tables=10 epochs=10"] + COMPAT_OK[4:]
        self.assertFails(lines, "compat", "only applicable to native", require_memory=True)

    # --require-memory in r4 fails: only applicable to native.
    def test_require_memory_not_applicable_to_r4(self):
        self.assertFails(R4_OK, "r4", "only applicable to native", require_memory=True)

    # An R5MEM line appended to compat fails mixed mode.
    def test_r5mem_in_compat_mixed(self):
        lines = COMPAT_OK + ["[x] R5MEM uploads=30 verified=10 tables=10 epochs=10"]
        self.assertFails(lines, "compat", "mixed mode")

    # An R5MEM line appended to r4 fails mixed mode.
    def test_r5mem_in_r4_mixed(self):
        lines = R4_OK + ["[x] R5MEM uploads=30 verified=10 tables=10 epochs=10"]
        self.assertFails(lines, "r4", "mixed mode")

    # A duplicated R5MEM line fails with duplicate R5MEM.
    def test_r5mem_duplicate_rejected(self):
        lines = NATIVE_MEM_OK + [NATIVE_MEM_OK[5]]
        self.assertFails(lines, "native", "duplicate R5MEM", require_memory=True)

    # epochs=many fails with malformed R5MEM.
    def test_r5mem_malformed_rejected(self):
        lines = swap(NATIVE_MEM_OK, "epochs=10", "epochs=many")
        self.assertFails(lines, "native", "malformed R5MEM", require_memory=True)

    # R5MEM placed before R5AA fails with must come after R5AA.
    def test_r5mem_before_r5aa_rejected(self):
        lines = NATIVE_MEM_OK[:4] + [NATIVE_MEM_OK[5]] + NATIVE_MEM_OK[4:5] + NATIVE_MEM_OK[6:]
        self.assertFails(lines, "native", "must come after R5AA", require_memory=True)

    # R5MEM placed after the end fails with must come before R5NATIVE end.
    def test_r5mem_after_end_rejected(self):
        lines = drop(NATIVE_MEM_OK, "R5MEM") + [NATIVE_MEM_OK[5]]
        self.assertFails(lines, "native", "must come before R5NATIVE end", require_memory=True)

    # verified=10 against tables=9 fails the verified/tables match.
    def test_r5mem_verified_not_tables_rejected(self):
        lines = swap(NATIVE_MEM_OK, "verified=10 tables=10", "verified=10 tables=9")
        self.assertFails(lines, "native", "verified=10 != tables=9", require_memory=True)

    # verified=9 (below presents) fails the must-equal check.
    def test_r5mem_verified_not_presents_rejected(self):
        lines = swap(NATIVE_MEM_OK, "verified=10 tables=10", "verified=9 tables=9")
        self.assertFails(lines, "native", "must equal", require_memory=True)

    # verified=3 fails the must-exceed-3 check.
    def test_r5mem_verified_not_above_3_rejected(self):
        lines = swap(NATIVE_MEM_OK, "verified=10 tables=10", "verified=3 tables=3")
        self.assertFails(lines, "native", "not > 3", require_memory=True)

    # uploads=29 against 3 per epoch fails uploads != 3*epochs.
    def test_r5mem_uploads_not_three_per_epoch_rejected(self):
        lines = swap(NATIVE_MEM_OK, "uploads=30", "uploads=29")
        self.assertFails(lines, "native", "uploads=29 != 3*epochs=30", require_memory=True)

    # epochs=0 fails (epochs must be positive).
    def test_r5mem_zero_epochs_rejected(self):
        lines = swap(NATIVE_MEM_OK, "uploads=30 verified=10 tables=10 epochs=10",
                     "uploads=0 verified=10 tables=10 epochs=0")
        self.assertFails(lines, "native", "epochs=0 is not positive", require_memory=True)

    # R5MEM is validated even without --require-memory (uploads rule still fires).
    def test_r5mem_validated_even_without_flag(self):
        lines = swap(NATIVE_MEM_OK, "uploads=30", "uploads=29")
        self.assertFails(lines, "native", "uploads=29 != 3*epochs=30")

    # R5PIPE (M3): exactly one, after R5MEM, before R5NATIVE debug/end,
    # draws == verified == presents == retired > 3, psos == hits == 1.
    def test_require_pipeline_missing_pipe_rejected(self):
        self.assertFails(NATIVE_MEM_OK, "native", "missing R5PIPE", require_pipeline=True)

    # --require-pipeline with R5MEM dropped fails missing R5MEM (pipeline implies memory).
    def test_require_pipeline_implies_require_memory(self):
        # R5PIPE present but no R5MEM: the implied memory requirement fails.
        lines = drop(NATIVE_PIPE_OK, "R5MEM")
        self.assertFails(lines, "native", "missing R5MEM", require_pipeline=True)

    # --require-pipeline on a log with neither marker fails missing R5MEM.
    def test_require_pipeline_missing_both_rejected(self):
        self.assertFails(NATIVE_OK, "native", "missing R5MEM", require_pipeline=True)

    # --require-pipeline in compat fails: only applicable to native.
    def test_require_pipeline_not_applicable_to_compat(self):
        self.assertFails(COMPAT_OK, "compat", "only applicable to native", require_pipeline=True)

    # --require-pipeline in r4 fails: only applicable to native.
    def test_require_pipeline_not_applicable_to_r4(self):
        self.assertFails(R4_OK, "r4", "only applicable to native", require_pipeline=True)

    # An R5PIPE line appended to compat fails mixed mode.
    def test_r5pipe_in_compat_mixed(self):
        lines = COMPAT_OK + ["[x] R5PIPE draws=10 verified=10 psos=1 hits=1"]
        self.assertFails(lines, "compat", "mixed mode")

    # An R5PIPE line appended to r4 fails mixed mode.
    def test_r5pipe_in_r4_mixed(self):
        lines = R4_OK + ["[x] R5PIPE draws=10 verified=10 psos=1 hits=1"]
        self.assertFails(lines, "r4", "mixed mode")

    # A duplicated R5PIPE line fails with duplicate R5PIPE.
    def test_r5pipe_duplicate_rejected(self):
        lines = NATIVE_PIPE_OK + [NATIVE_PIPE_OK[6]]
        self.assertFails(lines, "native", "duplicate R5PIPE", require_pipeline=True)

    # hits=one fails with malformed R5PIPE.
    def test_r5pipe_malformed_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "hits=1", "hits=one")
        self.assertFails(lines, "native", "malformed R5PIPE", require_pipeline=True)

    # psos=2 fails (psos must be 1).
    def test_r5pipe_psos_not_one_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "psos=1", "psos=2")
        self.assertFails(lines, "native", "R5PIPE psos=2 must be 1", require_pipeline=True)

    # hits=0 fails (hits must be 1).
    def test_r5pipe_hits_not_one_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "hits=1", "hits=0")
        self.assertFails(lines, "native", "R5PIPE hits=0 must be 1", require_pipeline=True)

    # verified=9 against draws=10 fails the draws/verified match.
    def test_r5pipe_draws_not_verified_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "draws=10 verified=10", "draws=10 verified=9")
        self.assertFails(lines, "native", "R5PIPE draws=10 != verified=9", require_pipeline=True)

    # draws=9 (below presents) fails the must-equal check.
    def test_r5pipe_draws_not_presents_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "draws=10 verified=10", "draws=9 verified=9")
        self.assertFails(lines, "native", "must equal", require_pipeline=True)

    # draws=3 fails the must-exceed-3 check.
    def test_r5pipe_draws_not_above_3_rejected(self):
        lines = swap(NATIVE_PIPE_OK, "draws=10 verified=10", "draws=3 verified=3")
        self.assertFails(lines, "native", "not > 3", require_pipeline=True)

    # R5PIPE before R5MEM fails with must come after R5MEM.
    def test_r5pipe_before_r5mem_rejected(self):
        lines = NATIVE_PIPE_OK[:5] + [NATIVE_PIPE_OK[6], NATIVE_PIPE_OK[5]] + NATIVE_PIPE_OK[7:]
        self.assertFails(lines, "native", "must come after R5MEM", require_pipeline=True)

    # R5PIPE after the debug summary fails with must come before R5NATIVE debug.
    def test_r5pipe_after_debug_rejected(self):
        lines = drop(NATIVE_PIPE_OK, "R5PIPE")
        lines = lines[:7] + [NATIVE_PIPE_OK[6]] + lines[7:]
        self.assertFails(lines, "native", "must come before R5NATIVE debug", require_pipeline=True)

    # R5PIPE after the end fails with must come before R5NATIVE end.
    def test_r5pipe_after_end_rejected(self):
        lines = drop(NATIVE_PIPE_OK, "R5PIPE") + [NATIVE_PIPE_OK[6]]
        self.assertFails(lines, "native", "must come before R5NATIVE end", require_pipeline=True)

    # R5PIPE is validated even without --require-pipeline (psos rule still fires).
    def test_r5pipe_validated_even_without_flag(self):
        lines = swap(NATIVE_PIPE_OK, "psos=1", "psos=2")
        self.assertFails(lines, "native", "R5PIPE psos=2 must be 1")

    # R5PIPE without R5MEM fails even without any require flag.
    def test_r5pipe_without_r5mem_rejected_even_without_flag(self):
        lines = drop(NATIVE_PIPE_OK, "R5MEM")
        self.assertFails(lines, "native", "requires an R5MEM marker before it")

    # Compat blocks reordered (end block before debug block) fail marker order.
    def test_order_violation(self):
        lines = COMPAT_OK[:2] + COMPAT_OK[4:] + COMPAT_OK[2:4]
        self.assertFails(lines, "compat", "marker order")

    # taa=many fails with malformed R5AA.
    def test_malformed_r5aa(self):
        lines = swap(R4_OK, "R5AA taa=1352 other=0", "R5AA taa=many")
        self.assertFails(lines, "r4", "malformed R5AA")

    # Dropping R5AA in r4 fails missing R5AA.
    def test_r4_missing_r5aa_truncated_after_active(self):
        self.assertFails(drop(R4_OK, "R5AA"), "r4", "missing R5AA")

    # Dropping R5AA in compat fails missing R5AA.
    def test_compat_missing_r5aa(self):
        self.assertFails(drop(COMPAT_OK, "R5AA"), "compat", "missing R5AA")

    # Dropping R5AA in native fails missing R5AA.
    def test_native_missing_r5aa(self):
        self.assertFails(drop(NATIVE_OK, "R5AA"), "native", "missing R5AA")

    # taa=0 in r4 fails (TAA must be positive there).
    def test_r5aa_taa_zero_rejected(self):
        lines = swap(R4_OK, "R5AA taa=1352 other=0", "R5AA taa=0 other=0")
        self.assertFails(lines, "r4", "taa=0 is not positive")

    # other=3 in compat fails (other must be 0 for this TAA profile).
    def test_r5aa_other_nonzero_rejected(self):
        lines = swap(COMPAT_OK, "R5AA taa=1893 other=0", "R5AA taa=1893 other=3")
        self.assertFails(lines, "compat", "must be 0 for this TAA profile")

    # other=1 in native fails (other must be 0 for this TAA profile).
    def test_native_r5aa_other_nonzero_rejected(self):
        lines = swap(NATIVE_OK, "R5AA taa=9 other=0", "R5AA taa=9 other=1")
        self.assertFails(lines, "native", "must be 0 for this TAA profile")

    # R5AA before the active line in r4 fails marker order.
    def test_r4_r5aa_before_active_misordered(self):
        lines = [R4_OK[0], R4_OK[2], R4_OK[1]]
        self.assertFails(lines, "r4", "marker order")

    # R5AA after the debug summary in native fails marker order.
    def test_native_r5aa_after_debug_misordered(self):
        lines = NATIVE_OK[:4] + NATIVE_OK[5:] + [NATIVE_OK[4]]
        self.assertFails(lines, "native", "marker order")

    # R5END only inside other text does not satisfy missing R5END.
    def test_embedded_marker_does_not_satisfy_missing_end(self):
        lines = drop(COMPAT_OK, "R5END") + [
            "[13.12.26 13:42:48.393] [13036] some text R5END retired=99"
        ]
        self.assertFails(lines, "compat", "missing R5END")

    # requested= only inside a note does not satisfy missing requested.
    def test_embedded_requested_does_not_satisfy(self):
        lines = drop(R4_OK, "requested=") + [
            "[13.12.26 13:42:24.918] [13036] note: R5START requested=renderer_r4"
        ]
        self.assertFails(lines, "r4", "missing R5START requested")

    # An R5END mention inside R5INFO text is not a marker; the log still passes.
    def test_marker_inside_r5info_text_is_not_a_marker(self):
        lines = COMPAT_OK[:4] + [
            "[13.12.26 13:42:48.393] [13036] R5INFO severity=2 id=7 see R5END retired=99"
        ] + swap(COMPAT_OK, "R5DEBUG enabled=0 errors=0 warnings=0",
                 "R5DEBUG enabled=1 errors=0 warnings=1")[4:]
        self.assertEqual(run(lines, "compat").errors, [])

    # --debug in r4 fails (flag not applicable).
    def test_r4_debug_flag_inapplicable(self):
        self.assertFails(R4_OK, "r4", "not applicable", debug=True)

    # partial=0 in native fails active marker mismatch.
    def test_native_partial_zero_rejected(self):
        lines = swap(NATIVE_OK, "partial=1", "partial=0")
        self.assertFails(lines, "native", "active marker mismatch")

    # world=native in native fails the native-world claim.
    def test_native_world_claim_rejected(self):
        lines = swap(NATIVE_OK, "world=r4", "world=native")
        self.assertFails(lines, "native", "native world")

    # Dropping services= in native fails missing R5NATIVE services.
    def test_native_missing_services(self):
        self.assertFails(drop(NATIVE_OK, "services="), "native", "missing R5NATIVE services")

    # A shortened services list fails services marker mismatch.
    def test_native_services_mismatch(self):
        lines = swap(NATIVE_OK, "services=load,resources,world,ui,imgui", "services=load,world")
        self.assertFails(lines, "native", "services marker mismatch")

    # presents=10 against retired=9 fails the presents/retired equality.
    def test_native_presents_not_retired(self):
        lines = swap(NATIVE_OK, "presents=10 retired=10", "presents=10 retired=9")
        self.assertFails(lines, "native", "!=")

    # presents=3 fails (presents must exceed 3).
    def test_native_presents_must_exceed_3(self):
        lines = swap(NATIVE_OK, "presents=10 retired=10", "presents=3 retired=3")
        self.assertFails(lines, "native", "not > 3")

    # Dropping first_present= in native fails missing first_present.
    def test_native_missing_first_present(self):
        self.assertFails(drop(NATIVE_OK, "first_present="), "native", "missing R5NATIVE first_present")

    # Native errors=1 fails: errors always fail.
    def test_native_errors_always_fail(self):
        lines = swap(NATIVE_OK, "debug=0 errors=0 warnings=0", "debug=1 errors=1 warnings=0")
        self.assertFails(lines, "native", "errors always fail")

    # Native warnings=2 with --debug fails: warnings fail under the flag.
    def test_native_warnings_fail_with_debug_flag(self):
        lines = swap(NATIVE_OK, "debug=0 errors=0 warnings=0", "debug=1 errors=0 warnings=2")
        self.assertFails(lines, "native", "warnings fail", debug=True)

    # An unknown R5NATIVE subkey line (world=native_level_done) is an error.
    def test_native_unknown_subkey_rejected(self):
        lines = NATIVE_OK + ["[x] R5NATIVE world=native_level_done"]
        report = run(lines, "native")
        self.assertTrue(report.errors)

    # An empty log fails with missing R5START requested.
    def test_empty_log_fails(self):
        self.assertFails([], "compat", "missing R5START requested")


# The CLI end to end: exit codes and JSON status per mode and flag.
class CliTests(unittest.TestCase):
    # Writes lines to a temp game.log and runs startup.main; returns (code, JSON).
    def run_cli(self, lines, mode, extra=()):
        with tempfile.TemporaryDirectory() as tmp:
            log_path = Path(tmp) / "game.log"
            log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            out = io.StringIO()
            with redirect_stdout(out):
                code = startup.main(
                    ["--mode", mode, "--log", str(log_path), "--exit-code", "0", *extra]
                )
            return code, json.loads(out.getvalue())

    # CLI native pass exits 0 with status pass and partial set.
    def test_cli_pass_exit0(self):
        code, data = self.run_cli(NATIVE_OK, "native")
        self.assertEqual(code, 0)
        self.assertEqual(data["status"], "pass")
        self.assertTrue(data["partial"])
        self.assertFalse(data["native_world_claimed"])

    # CLI --require-memory pass exits 0; verified=10 is reported.
    def test_cli_require_memory_pass_exit0(self):
        code, data = self.run_cli(NATIVE_MEM_OK, "native", extra=("--require-memory",))
        self.assertEqual(code, 0)
        self.assertTrue(data["require_memory"])
        self.assertEqual(data["markers"]["r5mem"]["verified"], 10)

    # CLI --require-memory on a log without R5MEM exits 1.
    def test_cli_require_memory_missing_exit1(self):
        code, data = self.run_cli(NATIVE_OK, "native", extra=("--require-memory",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI --require-memory in compat exits 1.
    def test_cli_require_memory_compat_exit1(self):
        code, data = self.run_cli(COMPAT_OK, "compat", extra=("--require-memory",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI --require-pipeline pass exits 0 and implies require_memory.
    def test_cli_require_pipeline_pass_exit0(self):
        code, data = self.run_cli(NATIVE_PIPE_OK, "native", extra=("--require-pipeline",))
        self.assertEqual(code, 0)
        self.assertTrue(data["require_pipeline"])
        self.assertTrue(data["require_memory"])
        self.assertEqual(data["markers"]["r5pipe"],
                         {"draws": 10, "verified": 10, "psos": 1, "hits": 1})

    # CLI --require-pipeline without R5PIPE exits 1 (memory implied too).
    def test_cli_require_pipeline_missing_exit1(self):
        code, data = self.run_cli(NATIVE_MEM_OK, "native", extra=("--require-pipeline",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")
        self.assertTrue(data["require_pipeline"])
        self.assertTrue(data["require_memory"])

    # CLI --require-pipeline in compat exits 1.
    def test_cli_require_pipeline_compat_exit1(self):
        code, data = self.run_cli(COMPAT_OK, "compat", extra=("--require-pipeline",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI with R5NATIVE end dropped exits 1 with status fail.
    def test_cli_fail_exit1(self):
        code, data = self.run_cli(drop(NATIVE_OK, "R5NATIVE end"), "native")
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI live without LEVELIVE present exits 1; live_present_count is 0.
    def test_cli_live_missing_present_exit1(self):
        code, data = self.run_cli(drop(LIVE_OK, "LEVELIVE present"), "live")
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")
        self.assertEqual(data["live_present_count"], 0)

    # CLI live pass exits 0 with status pass.
    def test_cli_live_pass_exit0(self):
        code, data = self.run_cli(LIVE_OK, "live")
        self.assertEqual(code, 0)
        self.assertEqual(data["status"], "pass")
        self.assertTrue(data["partial"])
        self.assertFalse(data["native_world_claimed"])
        self.assertEqual(data["live_present_count"], 2)
        self.assertEqual(data["markers"]["live_presents"], 2)
        self.assertTrue(data["require_memory"])
        self.assertTrue(data["require_pipeline"])

    # CLI --require-path direct pass exits 0; direct=2 is reported.
    def test_cli_require_path_pass_exit0(self):
        code, data = self.run_cli(LIVE_PATH_DIRECT_OK, "live", extra=("--require-path", "direct"))
        self.assertEqual(code, 0)
        self.assertEqual(data["status"], "pass")
        self.assertEqual(data["require_path"], "direct")
        self.assertEqual(data["markers"]["levelpath"]["direct"], 2)

    # CLI --require-path no-import without LEVELPATH exits 1.
    def test_cli_require_path_missing_exit1(self):
        code, data = self.run_cli(LIVE_OK, "live", extra=("--require-path", "no-import"))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI --require-path in native exits 1.
    def test_cli_require_path_native_exit1(self):
        code, data = self.run_cli(NATIVE_PIPE_OK, "native", extra=("--require-path", "direct"))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI --require-path with a bad choice exits 2 (argparse).
    def test_cli_require_path_bad_choice_exit2(self):
        with self.assertRaises(SystemExit) as ctx:
            startup.main(["--mode", "live", "--log", "Z:/no/such/game.log",
                          "--exit-code", "0", "--require-path", "wrapped"])
        self.assertEqual(ctx.exception.code, 2)

    # CLI r4 --live-control pass exits 0 with 2 view rows.
    def test_cli_live_control_pass_exit0(self):
        code, data = self.run_cli(CONTROL_OK, "r4", extra=("--live-control",))
        self.assertEqual(code, 0)
        self.assertEqual(data["status"], "pass")
        self.assertTrue(data["live_control"])
        self.assertEqual(data["markers"]["levelive_view_count"], 2)

    # CLI r4 --live-control without views exits 1.
    def test_cli_live_control_missing_views_exit1(self):
        code, data = self.run_cli(R4_OK, "r4", extra=("--live-control",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI --live-control in live mode exits 1.
    def test_cli_live_control_live_mode_exit1(self):
        code, data = self.run_cli(LIVE_OK, "live", extra=("--live-control",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI r4 --live-control --opaque-control pass exits 0.
    def test_cli_opaque_control_pass_exit0(self):
        code, data = self.run_cli(OPAQUE_OK, "r4", extra=("--live-control", "--opaque-control"))
        self.assertEqual(code, 0)
        self.assertEqual(data["status"], "pass")
        self.assertTrue(data["opaque_control"])
        self.assertTrue(data["partial"])
        self.assertFalse(data["native_world_claimed"])
        self.assertEqual(data["markers"]["levelopaque"], {"control": 1})

    # CLI --opaque-control without --live-control exits 1.
    def test_cli_opaque_control_without_live_control_exit1(self):
        code, data = self.run_cli(OPAQUE_OK, "r4", extra=("--opaque-control",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI LEVELOPAQUE under --live-control alone exits 1 (unrequested).
    def test_cli_levelopaque_unrequested_exit1(self):
        code, data = self.run_cli(OPAQUE_OK, "r4", extra=("--live-control",))
        self.assertEqual(code, 1)
        self.assertEqual(data["status"], "fail")

    # CLI with a missing log file exits 2.
    def test_cli_missing_log_exit2(self):
        out = io.StringIO()
        with redirect_stdout(out):
            code = startup.main(
                ["--mode", "r4", "--log", "Z:/no/such/game.log", "--exit-code", "0"]
            )
        self.assertEqual(code, 2)
        self.assertEqual(json.loads(out.getvalue())["status"], "fail")

    # CLI --output writes the JSON report file with status pass.
    def test_cli_output_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            log_path = Path(tmp) / "game.log"
            log_path.write_text("\n".join(R4_OK) + "\n", encoding="utf-8")
            out_path = Path(tmp) / "report.json"
            out = io.StringIO()
            with redirect_stdout(out):
                code = startup.main(
                    ["--mode", "r4", "--log", str(log_path), "--exit-code", "0",
                     "--output", str(out_path)]
                )
            self.assertEqual(code, 0)
            self.assertEqual(json.loads(out_path.read_text(encoding="utf-8"))["status"], "pass")


if __name__ == "__main__":
    unittest.main()
