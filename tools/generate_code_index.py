#!/usr/bin/env python3
"""Generate the single R5 code index (docs/CODE-INDEX.csv) from Git objects.

Intended repository location: tools/generate_code_index.py (beside
tools/common/ and tools/immersion_test/). Standard library only.

One row per (path, backend) for every path added or modified between the
upstream baseline and a pinned tree:

    path,backend,new or changed,description,author

- backend is the pinned tree the row describes: DX12, Vulkan or main.
  The same path can appear once per backend because the header comment,
  and therefore the description and byline, can differ between trees.
- "new or changed" is "new" for an added path and "changed" for a
  modified path. Deleted paths get no row, because there is no header to
  describe at the pin.
- description comes from the file's own header comment at the pin. A
  small explicit scope table also permits a contiguous comment block
  immediately above a named main type, namespace, function or shader
  source declaration for engine files whose file-level contract lives
  there. Every scope is path- and backend-specific; missing, ambiguous
  or non-adjacent anchors fail closed. No arbitrary internal comment,
  same-stem header, file name, fixed source line or commit message is
  used. Rows whose header is missing, too short, credit-only, a name
  echo, a narrow internal sentence or a credit fragment keep an empty
  description cell. Descriptions use complete, balanced sentence prefixes
  within 1000 characters, never arbitrary cuts; usage, path, credit and
  private-value candidates fail closed or fall back to an earlier complete
  sentence. Wrapped credits are joined for descriptions only. Accurate
  fallback-texture uses of "placeholder" are allowed; placeholder prose
  and boilerplate remain rejected. Three reviewed exact-equivalence
  records can reuse description text only after pin, blob, normalized-code
  and wording guards pass; donor authors are never reused.
- author preserves the header and explicitly scoped bylines at the pin
  plus public credits from docs/CREDITS.csv (see below). A Git commit
  author is never used as a source author.

Public credits (docs/CREDITS.csv): the only published CSV this tool
reads besides its own output. A credit row (path, source_commit,
source_blob, identity_verbatim, role_keyword) is applied to a
(path, backend) row only when the backend pin proves the connection:
the source_commit is an ancestor of the pin, or the source_blob is
byte-identical to the file blob at the pin (a shared identical file).
Rows that prove neither are rejected for that backend, so a DX12-only
credit can never land on the Vulkan row of the same path (or the other
way round). Exact roles are preserved: a non-empty role_keyword is
kept as "Role: Identity"; the identity itself is kept verbatim apart
from trailing sentence punctuation. Sentence fragments misparsed as
identities (for example "Model Name: when every image is held ...")
are rejected, never published as authors. Author cells retain the legacy
per-line parser; only proven display duplicates are removed, with distinct
roles and identity variants preserved.
Default credits input is docs/CREDITS.csv inside --repo when present;
--credits-csv overrides it with another read-only public snapshot.
No private contributor manifests are read.

This tool has no other published-CSV dependency: there is no reviewed
override file and no exceptions CSV. Its own generated index output is
excluded from indexing. Review findings are printed as run statistics
only; the single public CSV is docs/CODE-INDEX.csv.

Usage:
    python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv
    python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv --check
    python tools/generate_code_index.py --selftest

Override pins with full commit ids:
    --upstream <sha> --main <sha> --dx12 <sha> --vulkan <sha>

Index-v3 single-CSV generator for the end-of-6b index. Original v2 tool:
Muse Wonder (muse-wonder-1.0, Muse Code). Index-v3 scoped extraction:
Mistral Vibe (mistral-5-0-flash, T3 Code). AI-Model: mistral-5-0-flash
"""

import argparse
import csv
import hashlib
import io
import re
import subprocess
import sys
from pathlib import Path

UPSTREAM = "49d57a77563bdaa5ea3a8f43aa73673e3ad489e5"
PINS = {
    "main": "b2a621e347978587fe9829620ee239c383684628",
    "DX12": "33a51cd47a319d6c946d40403a7876a454ee3c3f",
    "Vulkan": "66a2d7097dcd62c5fb6d64c4e2c82eec475d0440",
}
BACKEND_ORDER = {"DX12": 0, "Vulkan": 1, "main": 2}
FIELDS = ["path", "backend", "new or changed", "description", "author"]
GENERATED_INDEX_PATH = "docs/CODE-INDEX.csv"
CREDITS_FIELDS = ["path", "source_commit", "source_blob",
                  "identity_verbatim", "role_keyword"]

RENDERER_BACKENDS = ("DX12", "Vulkan")
ALL_BACKENDS = ("DX12", "Vulkan", "main")
DX12_ONLY = ("DX12",)
VULKAN_ONLY = ("Vulkan",)

# Explicit file-contract scopes for comments the top-of-file parser cannot
# see. Each anchor is a unique declaration regex, never a source line number.
# The comment block must be contiguous and immediately above every anchor;
# missing, ambiguous or non-adjacent anchors reject the whole scope.
COMMENT_SCOPES = {
    "ogsr_engine/Include/level_post_blur_shader.h": (
        RENDERER_BACKENDS, (r"\binline\s+constexpr\s+char\s+source\s*\[\]",)),
    "ogsr_engine/Include/level_post_dof_shader.h": (
        RENDERER_BACKENDS, (r"\binline\s+constexpr\s+char\s+source\s*\[\]",)),
    "ogsr_engine/Include/level_post_pp_shader.h": (
        RENDERER_BACKENDS, (r"\binline\s+constexpr\s+char\s+source\s*\[\]",)),
    "ogsr_engine/Include/level_post_shafts_shader.h": (
        RENDERER_BACKENDS, (r"\binline\s+constexpr\s+char\s+source\s*\[\]",)),
    "ogsr_engine/Include/level_r4_aces_shader.h": (
        RENDERER_BACKENDS, (r"\binline\s+constexpr\s+char\s+source\s*\[\]",)),
    "ogsr_engine/Include/r4_stationary.h": (
        RENDERER_BACKENDS, (r"\binline\s+unsigned\s+startFrame\b",)),
    "ogsr_engine/Layers/xrRenderPC_R4/r4_freeze_bridge.h": (
        RENDERER_BACKENDS,
        (r"\bbool\s+before\s*\(", r"\bvoid\s+after\s*\(",
         r"\bbool\s+finish\s*\(")),
    "ogsr_engine/Layers/xrRenderPC_R4/r4_shadow_inputs.h": (
        VULKAN_ONLY,
        (r"\bstruct\s+Inputs\b", r"\bbool\s+record\s*\(",
         r"\bvoid\s+reject\s*\(")),
    "ogsr_engine/Layers/xrRenderPC_R4/r4_twin.h": (
        RENDERER_BACKENDS, (r"\bnamespace\s+r4twin\b",)),
    "ogsr_engine/Layers/xrRenderPC_R4/vk_level_backend.h": (
        VULKAN_ONLY,
        (r"\bvoid\s+VkInstallLevelBackend\s*\(",
         r"\bvk_frame::Resident\s+VkLevelResident\s*\(",
         r"\bvoid\s+VkFlushCollectFrame\s*\(",
         r"\bvoid\s+VkRefuseLoadedTerrain\s*\(")),
    "ogsr_engine/Layers/xrRenderPC_R4/vk_level_backend.cpp": (
        VULKAN_ONLY, (r"\bclass\s+VkLevelBackend\b",)),
    "ogsr_engine/xrGame/ImmersionReplay.h": (
        ALL_BACKENDS, (r"\bnamespace\s+ImmersionReplay\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_level_draw.h": (
        DX12_ONLY, (r"\bclass\s+LevelDiagnostic\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_post_bloom.h": (
        DX12_ONLY, (r"\bclass\s+PostBloom\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_post_blur.h": (
        DX12_ONLY, (r"\bclass\s+PostBlurPass\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_post_dof.h": (
        DX12_ONLY, (r"\bclass\s+PostDofPass\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_post_pp.h": (
        DX12_ONLY,
        (r"\bstruct\s+PostPpConstants\b", r"\bclass\s+PostPpPass\b")),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_post_shafts.h": (
        DX12_ONLY, (r"\bclass\s+PostShaftsPass\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_scope_depth.h": (
        DX12_ONLY, (r"\bclass\s+ScopeDepthPass\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_shadow_control.h": (
        DX12_ONLY, (r"\bstruct\s+ShadowControl\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_surface.h": (
        DX12_ONLY, (r"\bclass\s+LevelSurface\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_native_thermal.h": (
        DX12_ONLY,
        (r"\bstruct\s+ThermalResolve\b", r"\bstruct\s+ThermalTarget\b")),
    "ogsr_engine/Include/level_display.h": (
        VULKAN_ONLY, (r"\bstruct\s+Source\b",)),
    "ogsr_engine/Layers/xrRenderDX10/r5_preview_label.h": (
        DX12_ONLY, (r"\bclass\s+PreviewLabel\b",)),
    "ogsr_engine/xr_3da/Device_create.cpp": (
        VULKAN_ONLY, (r"\bclass\s+VkDeviceRender\b",)),
    "tools/renderer_research/copies/copies.h": (
        RENDERER_BACKENDS,
        (r"\bstruct\s+Record\b", r"\bstruct\s+Result\b",
         r"\bResult\s+account\s*\(")),
    "tools/renderer_research/fixture/fixture.h": (
        RENDERER_BACKENDS,
        (r"\bstruct\s+Fixture\b", r"\bFixture\s+read\s*\(",
         r"\bvoid\s+validate\s*\(", r"\bvoid\s+write\s*\(")),
    "tools/renderer_research/native12/fence_wait.h": (
        RENDERER_BACKENDS, (r"\binline\s+void\s+retire\s*\(",)),
    "tools/renderer_research/nativevk/device.h": (
        VULKAN_ONLY, (r"\btemplate\s*<class\s+F>",)),
    "tools/renderer_research/nativevk/frozen_image.h": (
        VULKAN_ONLY,
        (r"\btemplate\s*<class\s+Allocate,\s*class\s+Upload>",)),
    "tools/renderer_research/nativevk/game/buffers.h": (
        VULKAN_ONLY,
        (r"\binline\s+uint32_t\s+memoryType\s*\(",
         r"\bstruct\s+MappedBuffer\b", r"\bvoid\s+flush\s*\(\s*\)\s*const",
         r"\bvoid\s+invalidate\s*\(\s*\)\s*const")),
    "tools/renderer_research/nativevk/game/display.cpp": (
        VULKAN_ONLY,
        (r"\bProgramInfo\s+info\s*\(", r"\bstruct\s+DisplayPasses::State\b")),
    "tools/renderer_research/nativevk/game/flat.cpp": (
        VULKAN_ONLY,
        (r"\bstruct\s+Flat::State\b",
         r"\bvoid\s+record\s*\(\s*const\s+vkwsi::Frame",
         r"\bvoid\s+finishAfterWait\s*\(\s*const\s+vkwsi::Frame")),
    "tools/renderer_research/reference11/replay.cpp": (
        RENDERER_BACKENDS, (r"\bint\s+main\s*\(\s*int\s+argc",)),
    "tools/vulkan_research/test_flat_composition.cpp": (
        VULKAN_ONLY, (r"\bint\s+main\s*\(\s*int\s+argc",)),
    "tools/renderer_research/frozen/capture.h": (
        RENDERER_BACKENDS, (r"\bbool\s+capture\s*\(",)),
    "tools/renderer_research/frozen/replay11.cpp": (
        RENDERER_BACKENDS, (r"\bint\s+wmain\s*\(",)),
    "tools/renderer_research/frozen/replay12.cpp": (
        RENDERER_BACKENDS, (r"\bint\s+wmain\s*\(",)),
    "tools/renderer_research/nativevk/fixture.cpp": (
        VULKAN_ONLY, (r"\bint\s+main\s*\(",)),
    "tools/renderer_research/nativevk/linked.cpp": (
        VULKAN_ONLY, (r"\bint\s+wmain\s*\(",)),
    "tools/renderer_research/nativevk/linked_state_test.cpp": (
        VULKAN_ONLY, (r"\bint\s+wmain\s*\(",)),
    "tools/renderer_research/nativevk/offscreen/host.cpp": (
        VULKAN_ONLY, (r"\bint\s+main\s*\(",)),
    "tools/renderer_research/nativevk/opaque.cpp": (
        VULKAN_ONLY, (r"\bint\s+wmain\s*\(",)),
    "tools/renderer_research/nativevk/game/display_chain.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+DisplayChain::State\b",)),
    "tools/renderer_research/nativevk/game/display_pass.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+DisplayPass::State\b",)),
    "tools/renderer_research/nativevk/game/display_stage.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+DisplayStage::State\b",)),
    "tools/renderer_research/nativevk/game/emissive.cpp": (
        VULKAN_ONLY, (r"\buint32_t\s+record\s*\(",)),
    "tools/renderer_research/nativevk/game/exposure.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+Exposure::State\b",)),
    "tools/renderer_research/nativevk/game/flat.h": (
        VULKAN_ONLY, (r"\bclass\s+Flat\b",)),
    "tools/renderer_research/nativevk/game/forward.cpp": (
        VULKAN_ONLY, (r"\bvoid\s+record\s*\(",)),
    "tools/renderer_research/nativevk/game/game.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+Renderer\b",)),
    "tools/renderer_research/nativevk/game/grass.cpp": (
        VULKAN_ONLY, (r"\buint32_t\s+record\s*\(",)),
    "tools/renderer_research/nativevk/game/second_order.cpp": (
        VULKAN_ONLY, (r"\bvoid\s+record\s*\(",)),
    "tools/renderer_research/nativevk/game/tracers.cpp": (
        VULKAN_ONLY, (r"\bstruct\s+TracerPass::State\b",)),
    "tools/renderer_research/nativevk/game/textures.h": (
        VULKAN_ONLY, (r"\bclass\s+Textures\b",)),
    "tools/renderer_research/validation/dump.h": (
        VULKAN_ONLY, (r"\binline\s+void\s+dump_frame\s*\(",)),
}

SOURCE_EXTS = {
    ".h", ".hpp", ".hxx", ".inl", ".c", ".cpp", ".cxx", ".cc",
    ".hlsl", ".hlsli", ".frag", ".vert", ".comp", ".glsl",
    ".py", ".ps1", ".psm1", ".sh", ".js", ".ts", ".cmake", ".txt",
}
COMMENT_PREFIX = {
    ".py": ("#",), ".sh": ("#",), ".ps1": ("#",), ".psm1": ("#",),
    ".cmake": ("#",), ".txt": ("#", "//"),
}
EMAIL = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
LOCAL_PATH = re.compile(
    r"(?i)(?:[A-Z]:[\\/]|/home/|/mnt/|/Users/|\\Users\\)\S*")
CREDIT_WORD = re.compile(
    r"(?i)\b(?:author|authors|programmers?|co-authored-by|ai-model|copyright|"
    r"prepared by|written by|reviewed by|translated by|maintained by)\b"
    r"(?:\s*\([^)]*\))?\s*[:\-—–]")
MODEL_CREDIT = re.compile(
    r"(?i)(?:gpt[-\s]?\d|claude[-\s](?:opus|sonnet|haiku)|gemini\s+\d|"
    r"muse[-\s](?:spark|ember|wonder|code)|mistral|glm[-\s]?\d|"
    r"mimo|deepseek|grok\s+\d|amazon ergo|subq savant|qwen|"
    r"mai\s+code|antigravity|nemotron)")
DATE_TAIL = re.compile(
    r"(?i),?\s*(?:\d{1,2}\s+)?(?:january|february|march|april|may|june|"
    r"july|august|september|october|november|december)\s+\d{4}\.?$|"
    r",?\s*\d{1,2}/\d{1,2}/\d{4}\.?$")
DESCRIPTION_LIMIT = 1000
MONTH = (r"(?:january|february|march|april|may|june|july|august|"
         r"september|october|november|december)")
DATE_DETAIL = re.compile(
    rf"(?i)\b(?:\d{{1,2}}\s+)?{MONTH}\s+\d{{4}}\s*:\s*")
CREDIT_CONTINUATION = re.compile(
    rf"(?i)^(?:model\s+ID\b|provider\b|us\.amazon\.|google\s+antigravity\b|"
    rf"antigravity\b|code\s+harness\b|(?:\d{{1,2}}\s+)?{MONTH}\s+\d{{4}}\b)")
OPEN_ENDING = re.compile(
    r"(?i)(?:\b(?:a|an|the|and|or|by|for|from|with|without|into|of|to|in|"
    r"on|is|are|was|were|be|been|that|which|as|at|per|via)|[,;:\-–—(/])$")
USAGE_FRAGMENT = re.compile(
    r"(?i)^(?:usage\s*:|[a-z_][\w.-]*\s+(?:\[--?|<[^>]+>|\[[a-z ]+\.\.\.\])|"
    r"[a-z_][\w.-]*\s+[a-z_][\w.-]*\s+<[^>]+>|"
    r"(?:[a-z_][\w.-]*\.(?:py|ps1|psm1|sh|exe)|py|python|pytest|pwsh|powershell)"
    r"\s+--?[a-z0-9]|"
    r"(?:run|compile|first|from\s+a\s+visual\s+studio)\b.*:\s*$)")
NAME_FRAGMENT = re.compile(
    r"(?i)^[a-z_][\w.-]*\.(?:py|ps1|psm1|sh|cpp|exe)\s+(?:on|in|for|with)\b")
PATH_FRAGMENT = re.compile(r"(?i)^paths?\s+under\b")
BOILERPLATE_FRAGMENT = re.compile(
    r"(?i)^microsoft\s+visual\s+c\+\+\s+generated\s+resource\s+script\.?$")

# Reviewed exact-equivalence reuse evidence. These records intentionally pin
# both trees and both file blobs: a future refresh must fail closed until the
# code and wording are reviewed again. Donor author cells are never reused.
EQUIVALENCE_REUSE = (
    {
        "path": "ogsr_engine/Include/immersion_replay_script.h",
        "backend": "main",
        "pin": "b2a621e347978587fe9829620ee239c383684628",
        "blob": "b1f0e602265c59682da07211a66b934405d40663e534869c86789a8502ffd17a",
        "donor_backend": "Vulkan",
        "donor_pin": "66a2d7097dcd62c5fb6d64c4e2c82eec475d0440",
        "donor_blob": "74e5a819e0e3baf07bb93e6a77982538bb85a03580da17c3c169efd0cc5ee33b",
        "normalized": "441d3e888c98dd869f8206c9bdfba8f09001841309719de3192bd2af98e31cfb",
        "description": "Parser for immersion replay scripts: reads console, wait, mouse, marker and quit commands with optional fixed-step timing, and a parse failure names the first bad line.",
    },
    {
        "path": "tools/immersion_test/selftest/generate.py",
        "backend": "main",
        "pin": "b2a621e347978587fe9829620ee239c383684628",
        "blob": "0431cf54a0f436651badd4ef59e1173c6cfffed604f1db8542c34cb2ec0767cb",
        "donor_backend": "DX12",
        "donor_pin": "33a51cd47a319d6c946d40403a7876a454ee3c3f",
        "donor_blob": "aaf52dc29a42d22ce8c102b7ec503d7a143b4be9e7f1b062eff1328f8b9b2840",
        "normalized": "6c45b59e7b6a8c21d19891bd576ab58f3c91ab11c6d10c172111e6f1429dc44d",
        "description": "Synthetic A/B replay fixtures for the immersion selftest: per-label 4 s videos (moving red box, white flash at frames 30-36) with 180-row run.csv input/camera rows (yaw burst scaled 1 for A, 0.8 for B) and meta.json.",
    },
    {
        "path": "tools/immersion_test/selftest/generate.py",
        "backend": "main",
        "pin": "b2a621e347978587fe9829620ee239c383684628",
        "blob": "0431cf54a0f436651badd4ef59e1173c6cfffed604f1db8542c34cb2ec0767cb",
        "donor_backend": "Vulkan",
        "donor_pin": "66a2d7097dcd62c5fb6d64c4e2c82eec475d0440",
        "donor_blob": "aaf52dc29a42d22ce8c102b7ec503d7a143b4be9e7f1b062eff1328f8b9b2840",
        "normalized": "6c45b59e7b6a8c21d19891bd576ab58f3c91ab11c6d10c172111e6f1429dc44d",
        "description": "Synthetic A/B replay fixtures for the immersion selftest: per-label 4 s videos (moving red box, white flash at frames 30-36) with 180-row run.csv input/camera rows (yaw burst scaled 1 for A, 0.8 for B) and meta.json.",
    },
)


def git(repo, *args, binary=False):
    result = subprocess.run(
        ["git", "-C", str(repo), *args],
        capture_output=True, check=True)
    return result.stdout if binary else result.stdout.decode("utf-8", "replace")


def resolve(repo, ref):
    return git(repo, "rev-parse", ref).strip()


def diff_paths(repo, base, pin):
    """{path: 'A'|'M'|'D'|'T'} for base..pin, no rename detection."""
    out = git(repo, "diff", "--name-status", "--no-renames", "-z",
              base, pin)
    parts = out.split("\0")
    changes = {}
    i = 0
    while i < len(parts):
        status = parts[i]
        if not status:
            i += 1
            continue
        changes[parts[i + 1]] = status[0]
        i += 2
    return changes


def tree_blobs(repo, pin):
    """{path: blob_sha} for regular files at pin."""
    out = git(repo, "ls-tree", "-r", "-z", pin)
    blobs = {}
    for entry in out.split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t", 1)
        _mode, kind, sha = meta.split()
        if kind == "blob":
            blobs[path] = sha
    return blobs


def read_blobs(repo, shas):
    """Read many blobs with one cat-file --batch process."""
    if not shas:
        return {}
    proc = subprocess.Popen(
        ["git", "-C", str(repo), "cat-file", "--batch"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    blobs = {}
    for sha in sorted(shas):
        proc.stdin.write((sha + "\n").encode())
        proc.stdin.flush()
        header = proc.stdout.readline().decode().split()
        if len(header) < 3 or header[1] == "missing":
            continue
        size = int(header[2])
        data = proc.stdout.read(size)
        proc.stdout.read(1)
        blobs[sha] = data
    proc.stdin.close()
    proc.wait()
    proc.stdout.close()
    return blobs


def normalized_code_sha256(data, suffix):
    """Hash code without comments/formatting, or Python docstrings/AST locations."""
    if suffix == ".py":
        import ast
        try:
            tree = ast.parse(data.decode("utf-8-sig", "replace"))
        except SyntaxError:
            return None
        for node in ast.walk(tree):
            if isinstance(node, (ast.Module, ast.FunctionDef,
                                 ast.AsyncFunctionDef, ast.ClassDef)) \
                    and node.body and isinstance(node.body[0], ast.Expr) \
                    and isinstance(node.body[0].value, ast.Constant) \
                    and isinstance(node.body[0].value.value, str):
                node.body.pop(0)
        normalized = ast.dump(tree, include_attributes=False)
    else:
        text = data.decode("utf-8-sig", "replace")
        text = re.sub(r"//[^\n]*", "", text)
        text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
        normalized = re.sub(r"\s+", "", text)
    return hashlib.sha256(normalized.encode("utf-8")).hexdigest()


def sanitize(text):
    """Remove emails and local paths; return (clean_text, was_sanitized)."""
    cleaned = EMAIL.sub("", text)
    cleaned = LOCAL_PATH.sub("", cleaned)
    cleaned = re.sub(r"\s+", " ", cleaned).strip(" ,;")
    return cleaned, cleaned != re.sub(r"\s+", " ", text).strip()


def parenthesis_depth(text):
    """Return parenthesis balance, ignoring half-open interval closers."""
    depth = 0
    square_depth = 0
    for char in text:
        if char == "[":
            square_depth += 1
        elif char == "]":
            square_depth = max(0, square_depth - 1)
        elif char == "(":
            depth += 1
        elif char == ")":
            if depth == 0 and square_depth:
                continue
            depth -= 1
    return depth


def cut_contribution_tail(text):
    """Cut date/model/provider metadata after a contribution identity."""
    depth = 0
    for index, char in enumerate(text):
        if char == "(":
            depth += 1
            continue
        if char == ")":
            depth -= 1
            continue
        if depth != 0:
            continue
        if char == "." and re.match(r"\s+[A-Z]", text[index + 1:]):
            return text[:index]
        tail = text[index + 1:].lstrip()
        if char == ";":
            return text[:index]
        if char == "," and (text[:index].rstrip().endswith(")")
                            or re.match(rf"(?i)(?:(?:\d{{1,2}}\s+)?{MONTH}\s+\d{{4}}\b|"
                                        r"model\s+ID\b|provider\b|https?://)", tail)):
            return text[:index]
        if re.match(rf"(?i)\b(?:\d{{1,2}}\s+)?{MONTH}\s+\d{{4}}\b", text[index:]) \
                or re.match(r"(?i)\b(?:model\s+ID|provider)\b", text[index:]):
            return text[:index]
    return text


def parse_credit(line):
    """Author name(s) from one logical credit line, or None if not a credit."""
    text = line.strip().rstrip(".")
    if not text:
        return None
    model_match = MODEL_CREDIT.search(text)
    credit_match = CREDIT_WORD.search(text)
    prefix = text[:model_match.start()] if model_match else ""
    by_credit = bool(model_match and re.search(r"(?i)\bby\s*$", prefix))
    short_model = bool(model_match) and len(text.split()) <= 14 \
        and not re.search(r"[.!?]\s+\w+\s+\w+", text) \
        and (model_match.start() <= 20 or " by " in prefix)
    if not (credit_match or by_credit or short_model):
        return None
    if by_credit:
        # Contribution prose before "by" is not an identity. Keep the model
        # and its balanced parenthetical roles, but not date/provider tails.
        name = cut_contribution_tail(text[model_match.start():])
    elif credit_match:
        # Explicit Author/AI-Model lines can carry several identities and
        # model IDs. Preserve them verbatim rather than splitting roles.
        name = CREDIT_WORD.sub("", text, count=1).strip(" :-—–")
        name = DATE_TAIL.sub("", name).strip(" ,.")
    else:
        name = cut_contribution_tail(text[model_match.start():])
        name = DATE_TAIL.sub("", name).strip(" ,.")
    name = re.sub(r"(?i)^(?:by|from)\s+", "", name)
    name = re.sub(r"\s+", " ", name).strip(" ;,")
    name, _ = sanitize(name)
    return name or None


def credit_needs_continuation(logical):
    """True when a wrapped credit cannot yet be classified as complete."""
    if parenthesis_depth(logical) > 0:
        return True
    if logical.rstrip().endswith((",", " by", " after", " ID:", " provider:")):
        return True
    details = list(DATE_DETAIL.finditer(logical))
    if details:
        tail = logical[details[-1].end():].strip()
        if re.search(r"[.!?]\s+[A-Z]", tail):
            return False
        if not tail or not re.search(r"[.!?][\"']?\)?$", tail):
            return True
    return False


def join_credit_blocks(bodies):
    """Join wrapped credits without joining ordinary wrapped prose.

    A line ending in "by" starts a credit only when the next line names a
    model. This preserves valid prose such as "Used by" followed by a caller
    name, while consuming model-ID, provider, Antigravity and date wrappers.
    """
    joined = []
    index = 0
    while index < len(bodies):
        body = bodies[index]
        role_only = CREDIT_WORD.search(body) and not CREDIT_WORD.sub(
            "", body, count=1).strip(" :-—–")
        if role_only:
            logical = body
            index += 1
            while index < len(bodies) \
                    and re.match(r"^\S.*\s+-\s+\S+", bodies[index]) \
                    and not re.search(r"[.!?]", bodies[index]):
                logical += " " + bodies[index]
                index += 1
            joined.append(logical)
            continue
        is_credit = parse_credit(body) is not None
        if not is_credit and re.search(r"(?i)\bby$", body) \
                and index + 1 < len(bodies) \
                and MODEL_CREDIT.search(bodies[index + 1]):
            is_credit = True
        if not is_credit:
            joined.append(body)
            index += 1
            continue
        logical = body
        index += 1
        while index < len(bodies) and (
                credit_needs_continuation(logical)
                or (re.match(r"(?i)^by\b", bodies[index])
                    and MODEL_CREDIT.search(bodies[index]))):
            logical += " " + bodies[index]
            index += 1
        joined.append(logical)
    return joined


def role_entry(name, role):
    """Normalize an explicit role to 'Role: Name' without duplicating it."""
    role = re.sub(r"\s+", " ", (role or "")).strip()
    if not role:
        return name
    prefix = re.match(r"(?i)^" + re.escape(role) + r"\b\s*[:\-—–]?\s*",
                      name or "")
    if prefix:
        remainder = (name or "")[prefix.end():].strip()
        if not remainder:
            return name
        name = remainder
    return f"{role}: {name}"


def credit_display(body, name):
    """'Role: Name' when the source line carries an explicit role word."""
    role = re.search(
        r"(?i)\b(author|authors|programmers?|co-authored-by|ai-model|copyright|"
        r"prepared by|written by|reviewed by|translated by|maintained by)\b",
        body or "")
    return role_entry(name, role.group(1)) if role else name


def looks_like_sentence_fragment(identity):
    """True for descriptive clauses misparsed as a contributor identity."""
    if identity.count("(") != identity.count(")"):
        return True
    if re.search(r"\(\s*[;:,]", identity) \
            or re.search(r"(?i)\bmodel ID\s*:\s*[;)]", identity):
        return True
    if len(identity) > 90:
        return True
    if "):" in identity:
        return True
    if re.match(r"^[a-z]", identity.strip()):
        return True
    without_parens = re.sub(r"\([^)]*\)", "", identity)
    if ";" in without_parens:
        return True
    if re.search(r"[.!?]\s+[A-Za-z]", identity):
        return True
    if re.search(r"(?i)\b(?:developed|authored|written|reviewed|prepared|"
                 r"maintained)\s+by\b", without_parens):
        return True
    if re.search(r":\s+[a-z]", without_parens) and len(identity.split()) >= 5:
        return True
    return bool(re.search(r"(?i):\s+(?:when|as|the|a|an)\b", without_parens))


def clean_author_entry(entry):
    """Validate one final author entry; None for sentence fragments."""
    if not entry:
        return None
    body = re.sub(r"(?i)^(?:author|authors|programmers?|co-authored-by|ai-model|"
                  r"copyright|prepared by|written by|reviewed by|"
                  r"translated by|maintained by)\s*:\s*", "", entry.strip())
    if looks_like_sentence_fragment(body):
        return None
    clean, dirty = sanitize(entry)
    return entry if not dirty and clean == entry else None


AUTHOR_ROLE_PREFIX = re.compile(
    r"(?i)^(author|authors|programmers?|co-authored-by|ai-model|copyright|prepared by|"
    r"written by|reviewed by|translated by|maintained by)\s*:\s*")


def author_identity_key(entry):
    """Conservative (role, identity) key; punctuation variants stay distinct."""
    match = AUTHOR_ROLE_PREFIX.match(entry or "")
    role = match.group(1).casefold() if match else ""
    identity = (entry or "")[match.end():] if match else (entry or "")
    identity = re.sub(r"\s+", " ", identity).strip().rstrip(".,").casefold()
    return role, identity


def deduplicate_authors(entries):
    """Drop only proven display duplicates, preserving distinct roles."""
    cleaned = [clean for entry in entries
               if (clean := clean_author_entry(entry))]
    keys = [author_identity_key(entry) for entry in cleaned]
    explicit_identities = {identity for role, identity in keys if role}
    result, seen = [], set()
    for entry, key in zip(cleaned, keys):
        role, identity = key
        if not role and identity in explicit_identities:
            continue
        if key in seen:
            continue
        seen.add(key)
        result.append(entry)
    return result


def format_credit_entry(identity, role):
    """One published author entry, or None if the identity is unusable."""
    name = re.sub(r"\s+", " ", (identity or "")).strip().rstrip(".,").strip()
    if not name or looks_like_sentence_fragment(name):
        return None
    clean, dirty = sanitize(name)
    if dirty or clean != name:
        return None
    return role_entry(name, role)


LEGACY_MODEL_CREDIT = re.compile(
    r"(?i)(?:gpt[-\s]?\d|claude[-\s](?:opus|sonnet|haiku)|gemini\s+\d|"
    r"muse[-\s](?:spark|ember|wonder|code)|mistral|glm[-\s]?\d|"
    r"mimo|deepseek|grok\s+\d|amazon ergo|subq savant|qwen)")
LEGACY_CREDIT_WORD = re.compile(
    r"(?i)\b(?:author|authors|co-authored-by|ai-model|copyright|"
    r"prepared by|written by|reviewed by|translated by|maintained by)\b\s*[:\-—–]")


def parse_credit_legacy(line):
    """Original per-line author parser, retained to prevent credit drift."""
    text = line.strip().rstrip(".")
    if not text:
        return None
    model_match = LEGACY_MODEL_CREDIT.search(text)
    is_credit = bool(LEGACY_CREDIT_WORD.search(text)) or (
        bool(model_match) and len(text.split()) <= 14
        and not re.search(r"[.!?]\s+\w+\s+\w+", text)
        and (model_match.start() <= 20 or " by " in text[:model_match.start()]))
    if not is_credit and model_match and re.search(r"(?i)\bby\s+[^.]+$", text) \
            and model_match.start() > text.rfind(" by "):
        is_credit = True
    if not is_credit:
        return None
    if " by " in text and model_match and model_match.start() > text.rfind(" by "):
        text = text[text.rfind(" by ") + 4:]
    text = re.sub(r"(?i)^(?:N[\w.\-]*|lead \d+|phase [\w.]+)\b[^:]*?\bby\s+",
                  "", text)
    text = re.sub(r"(?i)^\(.*?\)\s+by\s+", "", text)
    model_at = LEGACY_MODEL_CREDIT.search(text)
    if model_at and model_at.start() > 0 and " by " in text[:model_at.start()]:
        text = text[model_at.start():]
    text = re.split(r"(?i)[;,]\s*(?:extending|extended)\b", text)[0]
    name = LEGACY_CREDIT_WORD.sub("", text, count=1).strip(" :-—–")
    name = re.sub(r"(?i)^(?:by|from)\s+", "", name)
    name = re.sub(r"(?i),?\s*model ID[: ][^;,)]+", "", name)
    name = re.sub(r"(?i)\(model ID[^)]*\)", "", name)
    name = DATE_TAIL.sub("", name).strip(" ,.")
    name = re.sub(r"\s+", " ", name).strip(" ;,")
    name, _ = sanitize(name)
    return name or None


def split_credit_line_legacy(body):
    """Original per-line descriptive/credit split for author preservation."""
    match = LEGACY_MODEL_CREDIT.search(body)
    if match and match.start() > 12 and body[:match.start()].rstrip().endswith("."):
        credit = parse_credit_legacy(body[match.start():])
        if credit:
            return body[:match.start()].strip(), credit_display(body, credit)
    credit = parse_credit_legacy(body)
    return None, credit_display(body, credit) if credit else None


def split_credit_line(body):
    """Split descriptive prose from one logical credit, including wrappers."""
    match = MODEL_CREDIT.search(body)
    credit = parse_credit(body)
    if match and not body[:match.start()].strip(" *-—–"):
        tail = body[match.start():]
        sentence = re.search(r"[.!?]\s+(?=\S)", tail)
        if sentence and parenthesis_depth(tail[:sentence.end()]) == 0:
            leading = parse_credit(tail[:sentence.end()])
            suffix = tail[sentence.end():].strip()
            if leading and suffix:
                return suffix, credit_display(body, leading)
    if match and credit and re.search(r"(?i)\bby\s*$", body[:match.start()]):
        tail = body[match.start():]
        sentence = re.search(r"[.!?]\s+(?=[A-Z])", tail)
        if sentence and not DATE_DETAIL.search(body) \
                and parenthesis_depth(tail[:sentence.end()]) == 0:
            suffix = tail[sentence.end():].strip()
            if suffix:
                return suffix, credit_display(body, credit)
    if match and match.start() > 12 and body[:match.start()].rstrip().endswith("."):
        if not credit:
            credit = parse_credit(body[match.start():])
        if credit:
            return body[:match.start()].strip(), credit_display(body, credit)
    role = CREDIT_WORD.search(body)
    if role and role.start() > 0:
        prefix = body[:role.start()].strip()
        role_credit = parse_credit(body[role.start():])
        if role_credit and len(prefix.split()) >= 3 \
                and re.search(r"[.!?][\"']?\)?$", prefix):
            return prefix, credit_display(body, role_credit)
    return None, credit_display(body, credit) if credit else None


INLINE_CREDIT = re.compile(
    r"(?i),\s*(?:authored|written|prepared|reviewed|maintained)\s+by\s+")
CREDIT_FRAGMENT = re.compile(
    r"(?i)\b(?:authored|written|prepared|reviewed|maintained)\s+by\b")


def split_inline_credit(body):
    """Remove an inline authored-by clause; keep its proven byline separate."""
    match = INLINE_CREDIT.search(body)
    if not match:
        return body, None
    name_start = match.end()
    end = None
    # Decimal version points are followed by digits, not a new sentence.
    for sentence in re.finditer(r"\.(?=\s+[A-Z]|$)", body[name_start:]):
        end = name_start + sentence.end()
        break
    if end is None:
        return body, None
    name = body[name_start:end].strip().rstrip(".").strip()
    entry = format_credit_entry(name, "Author")
    prefix = body[:match.start()].rstrip()
    suffix = body[end:].strip()
    descriptive = prefix
    if prefix and not prefix.endswith((".", "!", "?", ":", ";")):
        descriptive += "."
    if suffix:
        descriptive += " " + suffix
    return descriptive.strip(), entry


def comment_body(raw):
    """Body of a full-line // comment, or None for every other line."""
    line = raw.strip()
    if not line.startswith("//"):
        return None
    body = line[2:].strip()
    return body[2:].lstrip() if body.startswith("//") else body


def declaration_lines(lines):
    """Code-only lines with comments and raw-string bodies blanked out."""
    code_lines = []
    in_block_comment = False
    raw_end = None
    for raw in lines:
        stripped = raw.strip()
        if raw_end is not None:
            code_lines.append("")
            if raw_end in raw:
                raw_end = None
            continue
        if in_block_comment:
            code_lines.append("")
            if "*/" in raw:
                in_block_comment = False
            continue
        if stripped.startswith("//"):
            code_lines.append("")
            continue
        if stripped.startswith("/*"):
            code_lines.append("")
            if "*/" not in stripped:
                in_block_comment = True
            continue
        raw_start = re.search(r"R\"([A-Za-z0-9_]*)\(", raw)
        if raw_start:
            code_lines.append(raw[:raw_start.start()])
            token = ")" + raw_start.group(1) + "\""
            if token not in raw[raw_start.end():]:
                raw_end = token
            continue
        code_without_comment = raw.split("//", 1)[0]
        code = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '""',
                      code_without_comment)
        code_lines.append(code)
    return code_lines


def adjacent_comment_block(lines, anchor_index):
    """Contiguous // block immediately above an anchor, or None."""
    index = anchor_index - 1
    if index < 0 or comment_body(lines[index]) is None:
        return None
    block = []
    while index >= 0:
        body = comment_body(lines[index])
        if body is None:
            break
        block.append(body)
        index -= 1
    block.reverse()
    return block


def scoped_comment_lines(data, path, backend):
    """Extract an explicit path/backend scope, failing closed on any defect.

    Returns ( descriptive lines or None, bylines, scope problems ). No scope
    for this path/backend returns (None, [], []).
    """
    scope = COMMENT_SCOPES.get(path)
    if not scope or backend not in scope[0]:
        return None, [], []
    if b"\0" in data[:8192]:
        return None, [], ["binary-source"]
    try:
        text = data.decode("utf-8-sig")
    except UnicodeDecodeError:
        text = data.decode("utf-8", "replace")
    lines = text.splitlines()
    code_lines = declaration_lines(lines)
    collected, credits, problems = [], [], []
    for pattern in scope[1]:
        anchor = re.compile(pattern)
        matches = [i for i, line in enumerate(code_lines) if anchor.search(line)]
        if len(matches) != 1:
            problems.append("anchor-missing" if not matches else "anchor-ambiguous")
            continue
        block = adjacent_comment_block(lines, matches[0])
        if block is None:
            problems.append("anchor-not-adjacent")
            continue
        for body in block:
            if not body or re.fullmatch(r"[/\-*= ]+", body):
                continue
            if re.match(r"(?i)^(see|see also|frozen spec:)\b", body) \
                    or body.startswith("http"):
                continue
            body, inline_credit = split_inline_credit(body)
            if inline_credit and inline_credit not in credits:
                credits.append(inline_credit)
            _descriptive, credit = split_credit_line_legacy(body)
            if credit and credit not in credits:
                credits.append(credit)
        for body in join_credit_blocks(block):
            if not body or re.fullmatch(r"[/\-*= ]+", body):
                continue
            if re.match(r"(?i)^(see|see also|frozen spec:)\b", body) \
                    or body.startswith("http"):
                continue
            body, _inline_credit = split_inline_credit(body)
            descriptive, credit = split_credit_line(body)
            if descriptive:
                collected.append(descriptive)
            elif body and not credit:
                collected.append(body)
    if problems:
        return None, credits, problems
    if not collected:
        return None, credits, ["anchor-has-no-description"]
    return collected, credits, []


def substantive_placeholder(text):
    """True only for accurate fallback-asset prose, never placeholder boilerplate."""
    if re.search(r"(?i)\b(?:todo|fixme|lorem)\b", text):
        return False
    if re.match(r"(?i)^\s*placeholders?\b", text):
        return False
    if re.search(r"(?i)\b(?:this|the)\s+(?:file|module|header|description)\s+"
                 r"is\s+a\s+placeholder\b", text):
        return False
    if re.search(r"(?i)\b(?:these|they)\s+are\s+placeholders\b", text):
        return False
    if re.search(r"(?i)\bplaceholders?\b[^.]{0,80}\b(?:description|summary|"
                 r"prose|boilerplate|text|not paths|use literally|replace them)\b",
                 text):
        return False
    domain = re.compile(
        r"(?i)(?:\b(?:images?|dds|assets?|masks?|sequences?)\b|texture)")
    relation = re.compile(
        r"(?i)\b(?:fallback|missing|resolve[sd]?|lookup|choices?|"
        r"follow(?:ing)?|substitute|returns?)\b")
    for match in re.finditer(r"(?i)\bplaceholders?\b", text):
        context = text[max(0, match.start() - 100):match.end() + 100]
        if not (domain.search(text) and relation.search(context)):
            return False
    return True


def python_docstring_parts(data):
    """First-paragraph description and all docstring credits, separately."""
    import ast
    try:
        tree = ast.parse(data.decode("utf-8-sig", "replace"))
    except SyntaxError:
        return None, []
    doc = ast.get_docstring(tree)
    if not doc:
        return None, []
    stripped = doc.strip()
    collected, credits = [], []
    first = stripped.split("\n\n", 1)[0]
    for body in join_credit_blocks(first.splitlines()):
        descriptive, credit = split_credit_line(body.strip())
        if credit and credit not in credits:
            credits.append(credit)
        if descriptive:
            collected.append(descriptive)
        elif body.strip() and not credit:
            collected.append(body.strip())
    for body in join_credit_blocks(stripped.splitlines()):
        _descriptive, credit = split_credit_line(body.strip())
        if credit and credit not in credits:
            credits.append(credit)
    return (collected or None), credits


def python_docstring(data):
    """First paragraph of a Python module docstring, or None."""
    return python_docstring_parts(data)[0]


def header_lines(data, suffix):
    """Descriptive header lines and credit names from a blob, or (None, [])."""
    if b"\0" in data[:8192]:
        return None, []
    try:
        text = data.decode("utf-8-sig")
    except UnicodeDecodeError:
        text = data.decode("utf-8", "replace")
    lines = text.splitlines()
    if suffix == ".md":
        return markdown_description(lines), []
    if suffix == ".py":
        docstring = python_docstring(data)
        if docstring:
            credits = []
            bodies = [raw.strip().lstrip("# ") for raw in lines[:30]
                      if raw.strip().startswith("#")]
            for body in bodies:
                _desc, credit = split_credit_line_legacy(body)
                if credit and credit not in credits:
                    credits.append(credit)
            return docstring, credits
    prefixes = COMMENT_PREFIX.get(suffix, ("//",))
    bodies, collected, credits = [], [], []
    for raw in lines:
        line = raw.strip()
        if not bodies:
            if not line or line.startswith("#!"):
                continue
            if line.startswith(("#pragma once", "#ifndef ", "#define ")):
                continue
            if suffix in (".py", ".sh") and line.startswith("# -*-"):
                continue
        is_comment = any(line.startswith(p) for p in prefixes)
        if not is_comment and line.startswith("/*"):
            is_comment = True
        if is_comment:
            body = line
            for prefix in prefixes:
                if body.startswith(prefix):
                    body = body[len(prefix):]
                    break
            body = body.lstrip("*").strip()
            body = body[2:].lstrip() if body.startswith("//") else body
            if not body or re.fullmatch(r"[/\-*= ]+", body):
                continue
            if suffix in (".ps1", ".psm1") \
                    and re.match(r"(?i)^requires\b", body):
                continue
            if re.match(r"(?i)^(see|see also|frozen spec:)\b", body) \
                    or body.startswith("http") \
                    or re.match(r"(?i)^file:\s*\S+", body):
                continue
            bodies.append(body)
            continue
        if not line:
            if bodies:
                break
            continue
        # First code line ends the header unless no comment was found yet
        # and only prologue lines (#pragma/#include) have been seen.
        if bodies or not line.startswith(("#include", "#pragma")):
            break
    for body in bodies:
        _descriptive, credit = split_credit_line_legacy(body)
        if credit and credit not in credits:
            credits.append(credit)
    for body in join_credit_blocks(bodies):
        descriptive, credit = split_credit_line(body)
        if descriptive:
            collected.append(descriptive)
        elif body and not credit:
            collected.append(body)
    if not collected:
        return None, credits
    return collected, credits


def markdown_description(lines):
    """First usable paragraph of a Markdown file, markup flattened.

    Headings, credit/byline paragraphs, scope preambles, tables and usage
    commands are skipped. A path fragment fails closed instead of searching
    later local remarks for something that merely looks like a summary.
    """
    link_only = re.compile(
        r"^\s*(?=\[)(?:\[[^\]]+\]\([^)]*\)|[\s·|•–—-])+\s*$")
    paragraphs, current = [], []
    for raw in lines:
        line = raw.strip()
        if not line:
            if current:
                paragraphs.append(current)
                current = []
            continue
        if line.startswith("#"):
            if current:
                paragraphs.append(current)
                current = []
            paragraphs.append([line])
            continue
        current.append(line)
    if current:
        paragraphs.append(current)
    for para in paragraphs[:8]:
        first = para[0]
        if first.startswith(("#", "|", "-", "```")):
            continue
        credits = sum(1 for ln in para if parse_credit_legacy(ln))
        if credits >= max(1, len(para) // 2):
            continue
        joined = " ".join(para)
        if re.match(r"(?i)^(scope:|author|ai-model|prepared by|"
                    r"prior guidance|byline)", joined):
            continue
        sentences = re.split(r"(?<=[.!?])\s+", joined)
        while sentences and link_only.fullmatch(sentences[-1]):
            sentences.pop()
        if not sentences:
            continue
        joined = " ".join(sentences)
        text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", joined)
        text = text.replace("**", "").replace("`", "")
        text = re.sub(r"\s+", " ", text).strip()
        if PATH_FRAGMENT.match(text) or BOILERPLATE_FRAGMENT.match(text):
            return None
        if USAGE_FRAGMENT.match(text):
            continue
        return [text]
    return None


def complete_sentence_prefixes(text):
    """Complete, balanced prefixes within the limit, longest first.

    The full text is only a candidate when it fits. Shorter complete
    sentences remain fallbacks for a trailing usage or credit sentence;
    no candidate is ever an arbitrary character cut.
    """
    prefixes = [text] if len(text) <= DESCRIPTION_LIMIT else []
    for match in re.finditer(r"[.!?][\"']?\)?(?=\s+|$)", text):
        end = match.end()
        if end > DESCRIPTION_LIMIT:
            break
        prefix = text[:end].strip()
        if len(prefix) < 25 \
                or re.search(r"(?i)\b(?:e\.g|i\.e|cf|vs)\.$", prefix) \
                or parenthesis_depth(prefix) != 0:
            continue
        prefixes.append(prefix)
    unique = list(dict.fromkeys(prefixes))
    unique.sort(key=len, reverse=True)
    return unique


def source_fragment_reason(text):
    """Reject misleading source fragments before choosing a prefix."""
    if USAGE_FRAGMENT.match(text):
        if re.match(r"(?i)^usage\s*:", text) \
                or not re.search(r"(?:>|\])\s*:\s+\S", text):
            return "header-is-usage-fragment"
    if NAME_FRAGMENT.match(text):
        return "header-is-name-echo"
    if PATH_FRAGMENT.match(text):
        return "header-is-path-fragment"
    if BOILERPLATE_FRAGMENT.match(text):
        return "header-is-boilerplate"
    if re.match(r"(?i)^must\s+conform\s+to\s+(?:the\s+)?following\s+order\b", text):
        return "header-is-narrow-internal"
    return ""


def sentence_fragment_reason(text):
    """Reject a usage/path/boilerplate/name fragment at any sentence start."""
    if re.search(r"(?i)\busage\s*:", text) \
            or re.search(r"(?i)\b(?:run|compile)(?:\s+with)?\s*:\s*"
                         r"(?:python|py|pwsh|powershell|dxc|"
                         r"[a-z_][\w.-]*\.(?:py|ps1|psm1|sh|exe))", text) \
            or re.search(r"(?i)\bcheck\s*:\s*[a-z_][\w.-]*\s+[\[<]", text):
        return "header-is-usage-fragment"
    starts = [0]
    starts.extend(match.end() for match in re.finditer(
        r"[.!?][\"']?\)?\s+", text))
    for start in starts:
        reason = source_fragment_reason(text[start:])
        if reason:
            return reason
    return ""


def published_description_problem(text):
    """Guard the exact candidate text, never metadata beyond its cutoff."""
    if parenthesis_depth(text) != 0:
        return "header-has-unbalanced-parentheses"
    if OPEN_ENDING.search(text):
        return "header-has-open-ending"
    fragment = sentence_fragment_reason(text)
    if fragment:
        return fragment
    if re.search(r"(?i)\bcopyright\b", text):
        return "header-is-credit-fragment"
    if re.search(r"(?i)\bplaceholders?\b", text) \
            and not substantive_placeholder(text):
        return "header-is-placeholder"
    if re.search(r"(?i)\b(?:todo|fixme|lorem)\b", text):
        return "header-is-placeholder"
    if CREDIT_WORD.search(text) or MODEL_CREDIT.search(text):
        return "header-is-credit-fragment"
    return ""


def strip_credit_parentheticals(text):
    """Remove short balanced model-credit parentheses from description prose."""
    output = []
    index = 0
    while index < len(text):
        if text[index] != "(":
            output.append(text[index])
            index += 1
            continue
        depth = 1
        end = index + 1
        while end < len(text) and depth:
            if text[end] == "(":
                depth += 1
            elif text[end] == ")":
                depth -= 1
            end += 1
        if depth:
            output.append(text[index:])
            break
        content = text[index + 1:end - 1]
        model = MODEL_CREDIT.search(content)
        if model and model.start() <= 40 and len(content.split()) <= 24:
            index = end
            continue
        output.append(text[index])
        index += 1
    return "".join(output)


def build_description(header, path):
    """Join header lines into one complete description; None if unusable."""
    if not header:
        return None, "no-header-comment"
    text = " ".join(header)
    # Remove a parenthesized URL as one unit; never strip ordinary ()
    # function notation elsewhere in the source comment.
    text = re.sub(r"\(\s*https?://[^\s<>()\]]+\s*\)", "", text)
    text = re.sub(r"https?://[^\s<>()\]]+", "", text)
    text = strip_credit_parentheticals(text)
    text = re.sub(r"\s+", " ", text).strip().rstrip("/ ").strip()
    text = re.sub(r"\s+([,;:])", r"\1", text)
    text = re.sub(r"\s+\.(?=\s+[A-Z]|$)", ".", text)
    stem = Path(path).name
    # Strip a leading "file.ext -- " / "file.ext: " name echo prefix.
    text = re.sub(r"^" + re.escape(stem) + r"\s*[—–:-]\s*", "", text)
    text = re.sub(r"^" + re.escape(Path(path).stem) + r"\s*[—–:-]\s*", "", text)
    low = text.lower()
    words = text.split()
    if len(words) < 5 or len(text) < 25:
        return None, "header-too-short"
    reason = source_fragment_reason(text)
    if reason:
        return None, reason
    name_words = re.sub(r"[^a-z0-9 ]", " ", Path(path).stem.lower()).split()
    alpha_words = [w for w in re.sub(r"[^a-z0-9 ]", " ", low).split()
                   if w.isalpha()]
    if name_words and (alpha_words == name_words
                       or set(alpha_words) <= set(name_words)):
        return None, "header-is-name-echo"
    # A conditional or imperative fragment describes one internal step,
    # not the file (the Device_Initialize.cpp window sentence was one).
    if re.match(r"(?i)^(unless|if|when|once|setup the|register the|"
                r"create a|note:|see above|see below)\b", text):
        return None, "header-is-narrow-internal"
    # "interface for the CDetailManager class" only echoes the type name.
    if re.search(r"(?i)\b(?:interface|implementation) (?:for|of) the "
                 r"[A-Za-z_][\w:<>]* (?:class|struct|interface)\b", text) \
            and len(words) <= 8:
        return None, "header-is-name-echo"
    if re.fullmatch(r"(?i)implementation\s+of\s+.+\s+declared\s+in\s+\S+\.?", text):
        return None, "header-is-name-echo"
    if text.count("http") > 1 or low.startswith(("http", "frozen spec")):
        return None, "header-is-link-list"
    candidates = complete_sentence_prefixes(text)
    if not candidates:
        return None, "header-has-no-complete-prefix"
    first_problem = ""
    for candidate in candidates:
        candidate, dirty = sanitize(candidate)
        if dirty:
            problem = "header-has-private-value"
        else:
            problem = published_description_problem(candidate)
        if not problem:
            return candidate, ""
        if not first_problem:
            first_problem = problem
    return None, first_problem or "header-has-no-complete-prefix"


def equivalence_reuse_description(candidate, recipient_data, donor_data,
                                   recipient_pin, donor_pin, donor_description):
    """Apply one reviewed reuse record, or fail closed with an exact reason."""
    if recipient_pin != candidate["pin"] or donor_pin != candidate["donor_pin"]:
        return None, "reuse-pin-mismatch"
    if hashlib.sha256(recipient_data).hexdigest() != candidate["blob"]:
        return None, "reuse-recipient-blob-mismatch"
    if hashlib.sha256(donor_data).hexdigest() != candidate["donor_blob"]:
        return None, "reuse-donor-blob-mismatch"
    suffix = Path(candidate["path"]).suffix.lower()
    recipient_normalized = normalized_code_sha256(recipient_data, suffix)
    donor_normalized = normalized_code_sha256(donor_data, suffix)
    if recipient_normalized != candidate["normalized"] \
            or donor_normalized != candidate["normalized"] \
            or recipient_normalized != donor_normalized:
        return None, "reuse-code-mismatch"
    if donor_description != candidate["description"]:
        return None, "reuse-wording-mismatch"
    description, problem = build_description(
        [candidate["description"]], candidate["path"])
    if description != candidate["description"] or problem:
        return None, "reuse-guard-rejected"
    return description, ""


def load_credits_csv(path):
    """Raw public credit rows from a CREDITS.csv, grouped by path.

    Each row keeps source_commit/source_blob/identity/role verbatim.
    Backend proof is applied later, per pin, in credits_for_backend().
    Rows without a path, source commit or usable identity are dropped
    here and counted; narrative rows therefore never reach the index.
    """
    grouped, dropped = {}, {"no-path-or-commit": 0, "no-identity": 0,
                            "false-positive": 0}
    if not path or not Path(path).exists():
        return grouped, dropped
    with Path(path).open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        missing = [f for f in CREDITS_FIELDS if f not in (reader.fieldnames or [])]
        if missing:
            raise SystemExit(f"Credits CSV lacks columns {missing}: {path}")
        for row in reader:
            file_path = (row.get("path") or "").strip()
            commit = (row.get("source_commit") or "").strip()
            if not file_path or not commit:
                dropped["no-path-or-commit"] += 1
                continue
            if not (row.get("identity_verbatim") or "").strip():
                dropped["no-identity"] += 1
                continue
            entry = format_credit_entry(row.get("identity_verbatim"),
                                         row.get("role_keyword"))
            if not entry:
                dropped["false-positive"] += 1
                continue
            grouped.setdefault(file_path, []).append({
                "entry": entry,
                "source_commit": commit,
                "source_blob": (row.get("source_blob") or "").strip(),
            })
    return grouped, dropped


def is_ancestor(repo, ancestor, descendant, cache):
    key = (ancestor, descendant)
    if key not in cache:
        result = subprocess.run(
            ["git", "-C", str(repo), "merge-base", "--is-ancestor",
             ancestor, descendant], capture_output=True)
        cache[key] = result.returncode == 0
    return cache[key]


def credits_for_backend(repo, grouped, backend, pin, tree, cache, audit):
    """{path: [entry, ...]} proven for one backend pin.

    A row is accepted only on source_commit ancestry of the pin, or on
    source_blob equality with the file blob at the pin. Anything else
    is a cross-backend (or foreign-history) false positive for this row.
    """
    accepted = {}
    for path, records in grouped.items():
        entries = []
        for record in records:
            by_ancestry = is_ancestor(repo, record["source_commit"], pin, cache)
            by_blob = bool(record["source_blob"]) \
                and tree.get(path) == record["source_blob"]
            if not (by_ancestry or by_blob):
                audit["rejected-no-backend-proof"] += 1
                continue
            audit["accepted-by-ancestry" if by_ancestry
                  else "accepted-by-same-blob"] += 1
            if record["entry"] not in entries:
                entries.append(record["entry"])
        if entries:
            accepted[path] = entries
    _ = backend
    return accepted


def csv_bytes(rows, fields):
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue().encode("utf-8")


def generate(repo, pins, base, credits_grouped, exclude_paths=()):
    excluded = set(exclude_paths)
    excluded.add(GENERATED_INDEX_PATH)
    changes, trees = {}, {}
    for backend, pin in pins.items():
        delta = diff_paths(repo, base, pin)
        changes[backend] = {path: state for path, state in delta.items()
                            if path not in excluded}
        trees[backend] = tree_blobs(repo, pin)
    needed = set()
    for backend, delta in changes.items():
        for path, state in delta.items():
            if state != "D" and path in trees[backend]:
                needed.add(trees[backend][path])
    blobs = read_blobs(repo, needed)
    ancestor_cache = {}
    from collections import Counter as _Counter
    credit_audit = _Counter()
    backend_credits = {
        backend: credits_for_backend(repo, credits_grouped, backend, pin,
                                     trees[backend], ancestor_cache,
                                     credit_audit)
        for backend, pin in pins.items()
    }
    rows, issues, published = [], [], {}
    stats = {}
    from collections import Counter
    for backend in sorted(pins, key=lambda b: BACKEND_ORDER[b]):
        provenance = Counter()
        described = excepted = author_gaps = 0
        for path in sorted(changes[backend]):
            state = changes[backend][path]
            change = "new" if state == "A" else "changed"
            if state == "D":
                issues.append({"path": path, "backend": backend,
                               "new or changed": change,
                               "reasons": "deleted-no-header-at-pin",
                               "header excerpt": ""})
                excepted += 1
                continue
            data = blobs.get(trees[backend][path], b"")
            suffix = Path(path).suffix.lower()
            header, header_credits = header_lines(data, suffix)
            description, problem = (None, "no-header-comment") \
                if header is None else build_description(header, path)
            scoped_credits = []
            scope_problems = []
            scoped_attempted = False
            excerpt_lines = header
            source_kind = "file-header" if description else ""
            if not description:
                scoped, scoped_credits, scope_problems = scoped_comment_lines(
                    data, path, backend)
                scoped_attempted = scoped is not None or bool(scope_problems)
                if scoped is not None:
                    combined = list(header or [])
                    if problem == "header-too-short" and combined and scoped \
                            and not re.search(r"[.!?][\"']?\)?$", combined[-1].strip()) \
                            and re.match(r"^[A-Z0-9]", scoped[0]):
                        combined[-1] = combined[-1].rstrip() + "."
                    combined += scoped
                    excerpt_lines = combined
                    scoped_description, scoped_problem = build_description(
                        combined, path)
                    if not scoped_description:
                        alone_description, alone_problem = build_description(scoped, path)
                        if alone_description:
                            scoped_description = alone_description
                            scoped_problem = alone_problem
                            excerpt_lines = scoped
                    if scoped_description:
                        description = scoped_description
                        problem = scoped_problem
                        source_kind = "scoped-comment"
                    else:
                        problem = scoped_problem
                elif scope_problems:
                    problem = ";".join(scope_problems)
            reuse_reasons = []
            if not description:
                for candidate in EQUIVALENCE_REUSE:
                    if (path, backend) != (candidate["path"], candidate["backend"]):
                        continue
                    donor_backend = candidate["donor_backend"]
                    donor_row = published.get((path, donor_backend), {})
                    donor_data = blobs.get(
                        trees.get(donor_backend, {}).get(path), b"")
                    reused, reason = equivalence_reuse_description(
                        candidate, data, donor_data, pins[backend],
                        pins.get(donor_backend, ""), donor_row.get("description", ""))
                    if reused:
                        description = reused
                        problem = ""
                        source_kind = "equivalence-reuse"
                        excerpt_lines = [reused]
                        break
                    reuse_reasons.append(f"{donor_backend}:{reason}")
                if not description and reuse_reasons:
                    problem = ";".join(reuse_reasons)
            if header is None and header_credits and not description \
                    and not scoped_attempted and not reuse_reasons:
                problem = "header-only-credits"
            provenance[source_kind or "none"] += 1
            authors = deduplicate_authors(
                list(header_credits) + scoped_credits
                + backend_credits[backend].get(path, []))
            reasons = [problem] if problem else []
            if not authors:
                author_gaps += 1
            if description:
                described += 1
            else:
                excepted += 1
                description = ""
            rows.append({"path": path, "backend": backend,
                         "new or changed": change,
                         "description": description,
                         "author": "; ".join(authors)})
            published[(path, backend)] = rows[-1]
            # Missing bylines are counted, not treated as description errors.
            # Issues stay in memory for audits; no exceptions CSV is written.
            if reasons and not description:
                excerpt = sanitize(" ".join(excerpt_lines or [])[:200])[0]
                issues.append({"path": path, "backend": backend,
                               "new or changed": change,
                               "reasons": ";".join(reasons),
                               "header excerpt": excerpt})
            elif reasons and description and "sanitized" in ";".join(reasons):
                excerpt = sanitize(" ".join(excerpt_lines or [])[:200])[0]
                issues.append({"path": path, "backend": backend,
                               "new or changed": change,
                               "reasons": ";".join(reasons),
                               "header excerpt": excerpt})
        stats[backend] = (described, excepted, author_gaps, dict(provenance))
    rows.sort(key=lambda r: (r["path"], BACKEND_ORDER[r["backend"]]))
    issues.sort(key=lambda r: (r["path"], BACKEND_ORDER[r["backend"]]))
    return rows, issues, stats, dict(credit_audit)


def selftest():
    header, credits = header_lines(
        b"// widget.h - draws the widget list for the panel.\n"
        b"// The caller owns the list; entries stay valid until the next frame.\n"
        b"// Author: Example Dev (example-1.0, Codex), 1 December 2026.\n"
        b"#pragma once\n", ".h")
    description, problem = build_description(header, "x/widget.h")
    assert description.startswith("draws the widget list"), description
    assert credits == ["Author: Example Dev (example-1.0, Codex)"], credits
    none_desc, reason = build_description(None, "x/none.cpp")
    assert none_desc is None and reason == "no-header-comment"
    clean, dirty = sanitize("see /home/example/file and person@example.invalid end")
    assert "/home" not in clean and "@" not in clean and dirty
    echo, reason = build_description(["widget"], "x/widget.cpp")
    assert echo is None and reason in ("header-too-short", "header-is-name-echo")
    narrow, reason = build_description(
        ["Unless a substitute handle has been specified, create a "
         "window to render into for this internal step"],
        "x/Device_Initialize.cpp")
    assert narrow is None and reason == "header-is-narrow-internal", reason
    # A comment inside a function body is not a file header.
    internal, _c = header_lines(
        b'#include "x.h"\n\nstatic void f()\n{\n'
        b"    // Unless a substitute handle has been specified, create a\n"
        b"    // window to render into for this internal step\n}\n", ".cpp")
    assert internal is None, internal
    # Explicit scopes use a unique adjacent declaration and respect backend.
    scope_path = "ogsr_engine/Include/r4_stationary.h"
    scoped_data = (
        b"#pragma once\nnamespace r4_stationary\n{\n"
        b"// C++17 inline storage is shared by the engine static libraries.\n"
        b"// Zero means unarmed for consumers and replay markers.\n"
        b"inline unsigned startFrame = 0;\n}\n")
    scoped, scoped_credits, problems = scoped_comment_lines(
        scoped_data, scope_path, "DX12")
    assert not problems and not scoped_credits, (problems, scoped_credits)
    scoped_description, scoped_problem = build_description(scoped, scope_path)
    assert scoped_description.startswith("C++17 inline storage"), scoped_problem
    assert scoped_comment_lines(scoped_data, scope_path, "main") == (None, [], [])
    _missing, _credits, problems = scoped_comment_lines(
        b"#pragma once\n", scope_path, "DX12")
    assert problems == ["anchor-missing"], problems
    _distant, _credits, problems = scoped_comment_lines(
        b"// C++17 inline storage is shared by engine static libraries.\n\n"
        b"inline unsigned startFrame = 0;\n", scope_path, "DX12")
    assert problems == ["anchor-not-adjacent"], problems
    # Verified tools scopes add multi-declaration and template anchors.
    assert len(COMMENT_SCOPES) == 56, len(COMMENT_SCOPES)
    assert sum(len(backends) for backends, _anchors in COMMENT_SCOPES.values()) == 73
    tools_scope_path = "tools/renderer_research/fixture/fixture.h"
    tools_data = (
        b"#pragma once\n"
        b"// A whole fixture as its ordered records.\n"
        b"struct Fixture { int records; };\n"
        b"// Read and validate one fixture; throws on any malformed record.\n"
        b"Fixture read(std::istream& input);\n"
        b"// Validate record order, counts, references and draw ranges; throws.\n"
        b"void validate(const Fixture& fixture);\n"
        b"// Validate, then write the fixture back in canonical text form.\n"
        b"void write(std::ostream& output, const Fixture& fixture);\n")
    scoped, scoped_credits, problems = scoped_comment_lines(
        tools_data, tools_scope_path, "DX12")
    assert not problems and not scoped_credits, (problems, scoped_credits)
    scoped_description, scoped_problem = build_description(scoped, tools_scope_path)
    assert scoped_description.startswith("A whole fixture as its ordered records."), scoped_problem
    assert scoped_comment_lines(tools_data, tools_scope_path, "main") == (None, [], [])
    template_path = "tools/renderer_research/nativevk/device.h"
    template_data = (
        b"#pragma once\n"
        b"// Creates a validated Vulkan 1.3 device with dynamic rendering.\n"
        b"template <class F>\n"
        b"void withDevice(F work) {}\n")
    scoped, _credits, problems = scoped_comment_lines(
        template_data, template_path, "Vulkan")
    assert not problems, problems
    scoped_description, scoped_problem = build_description(scoped, template_path)
    assert scoped_description == \
        "Creates a validated Vulkan 1.3 device with dynamic rendering.", scoped_problem
    assert scoped_comment_lines(template_data, template_path, "DX12") == (None, [], [])
    # Real fallback-texture prose survives; placeholder boilerplate does not.
    fallback, reason = build_description(
        ["Missing textures resolve to a fallback placeholder image for the level."],
        "x/texture.h")
    assert fallback and not reason, reason
    boilerplate, reason = build_description(
        ["Placeholder texture description for this module."], "x/texture.h")
    assert boilerplate is None and reason == "header-is-placeholder"
    prose, reason = build_description(
        ["This module is a placeholder for texture lookup and fallback images."],
        "x/texture.h")
    assert prose is None and reason == "header-is-placeholder"
    # Inline bylines leave the description but never become sentence fragments.
    body, inline = split_inline_credit(
        "Release diagnostic, authored by GPT-6.1 Terra. The caller selects frames")
    assert body == "Release diagnostic. The caller selects frames", body
    assert inline == "Author: GPT-6.1 Terra", inline
    fragment, reason = build_description(
        ["Release diagnostic authored by GPT-6.1 Terra for frame captures."],
        "x/r4_twin.h")
    assert fragment is None and reason == "header-is-credit-fragment"
    # Backend credit entries keep exact roles and reject fragments.
    assert format_credit_entry("Example Dev.", "Author") == "Author: Example Dev"
    assert format_credit_entry("Author GPT-6.3 Astra", "Author") == \
        "Author: GPT-6.3 Astra"
    assert format_credit_entry(
        "Claude Sonnet 5.6: when every image is held and a new one "
        "finds no room", "") is None
    assert format_credit_entry("Amazon Ergo 1.0 (model ID: x; provider:", "") is None
    assert FIELDS == ["path", "backend", "new or changed",
                      "description", "author"]
    assert GENERATED_INDEX_PATH == "docs/CODE-INDEX.csv"
    print("selftest: OK")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--credits-csv", type=Path, default=None,
                        help="public CREDITS.csv (default: docs/CREDITS.csv "
                             "inside --repo when present)")
    parser.add_argument("--upstream", default=UPSTREAM)
    parser.add_argument("--main", default=PINS["main"])
    parser.add_argument("--dx12", default=PINS["DX12"])
    parser.add_argument("--vulkan", default=PINS["Vulkan"])
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--selftest", action="store_true")
    args = parser.parse_args(argv)
    if args.selftest:
        return selftest()
    if not args.repo or not args.out:
        parser.error("--repo and --out are required unless --selftest")
    pins = {"main": resolve(args.repo, args.main),
            "DX12": resolve(args.repo, args.dx12),
            "Vulkan": resolve(args.repo, args.vulkan)}
    base = resolve(args.repo, args.upstream)
    credits_path = args.credits_csv or (args.repo / "docs" / "CREDITS.csv")
    credits_grouped, dropped = load_credits_csv(credits_path)
    credits_sha = hashlib.sha256(Path(credits_path).read_bytes()).hexdigest() \
        if Path(credits_path).exists() else "absent"
    print(f"credits: sha256={credits_sha} "
          f"paths={len(credits_grouped)} dropped={dropped}")
    exclude_paths = set()
    try:
        exclude_paths.add(args.out.resolve().relative_to(
            args.repo.resolve()).as_posix())
    except ValueError:
        pass
    rows, issues, stats, credit_audit = generate(
        args.repo, pins, base, credits_grouped, exclude_paths)
    payload = csv_bytes(rows, FIELDS)
    digest = hashlib.sha256(payload).hexdigest()
    for backend, (described, excepted, gaps, prov) in sorted(
            stats.items(), key=lambda kv: BACKEND_ORDER[kv[0]]):
        print(f"{backend}: {described} described, {excepted} undescribed, "
              f"{gaps} without byline, provenance={prov}")
    print(f"credit-audit: {credit_audit}")
    from collections import Counter
    issue_reasons = Counter(reason for issue in issues
                            for reason in issue["reasons"].split(";") if reason)
    print(f"review-reasons: {dict(sorted(issue_reasons.items()))}")
    print(f"rows={len(rows)} review-issues={len(issues)} sha256={digest}")
    if args.check:
        current = args.out.read_bytes() if args.out.exists() else b""
        if current != payload:
            print(f"STALE: {args.out} does not match regenerated bytes")
            return 1
        print("check: OK (byte-for-byte)")
        return 0
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(payload)
    print(f"wrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
