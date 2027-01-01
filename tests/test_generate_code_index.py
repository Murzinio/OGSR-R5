"""Tests for index-v3 tools/generate_code_index.py.

Original v2 tests: Muse Wonder (muse-wonder-1.0, Muse Code).
Index-v3 regressions: Mistral Vibe (mistral-5-0-flash, T3 Code).
AI-Model: mistral-5-0-flash

Synthetic Git repositories only: no real pins, private paths or emails.
The Git commit author is deliberately different from every file byline,
so a passing run also proves commit authors are never source authors.
"""

import contextlib
import csv
import hashlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import generate_code_index as gen  # noqa: E402

COMMITTER = "Commit Bot"


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args],
                          check=True, capture_output=True, text=True).stdout.strip()


def write(repo, path, text):
    target = Path(repo, path)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf-8")


def commit_all(repo, message):
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", message)
    return git(repo, "rev-parse", "HEAD")


def description_from_header(header, path, _suffix=None):
    return gen.build_description(header, path)


class BackendCreditTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name, "repo")
        self.repo.mkdir()
        git(self.repo, "init", "-q", "-b", "main")
        git(self.repo, "config", "user.name", COMMITTER)
        git(self.repo, "config", "user.email", "commit-bot@example.invalid")
        write(self.repo, "src/thing.cpp",
              "// old thing implementation with no usable summary\nint old_thing;\n")
        write(self.repo, "src/shared.h", "#pragma once\n// old shared header\n")
        write(self.repo, "src/internal.cpp",
              '#include "x.h"\n\nstatic void f()\n{\n'
              "    // Unless a substitute handle has been specified, create a\n"
              "    // window to render into for this internal step\n}\n")
        write(self.repo, "docs/CODE-INDEX.csv", "old generated index\n")
        write(self.repo, "docs/custom-index.csv", "old custom index\n")
        self.base = commit_all(self.repo, "base")
        # DX12 branch: own byline, and the shared header in its final form.
        git(self.repo, "checkout", "-q", "-b", "dx")
        write(self.repo, "src/thing.cpp",
              "// Thing module for the DX test rig and its frame checks.\n"
              "// Author: DX Author (dx-1.0, Codex)\nint dx_thing;\n")
        write(self.repo, "src/shared.h",
              "#pragma once\n// Shared header for both test rigs and checks.\n"
              "// Author: Shared Author (shared-1.0, Codex)\n")
        write(self.repo, "src/internal.cpp",
              '#include "x.h"\n\nstatic void f()\n{\n'
              "    // Unless a substitute handle has been specified, create a\n"
              "    // window to render into for this internal step\n}\n"
              "int dx_internal;\n")
        write(self.repo, "docs/CODE-INDEX.csv", "dx generated index\n")
        write(self.repo, "docs/custom-index.csv", "dx custom index\n")
        self.dx = commit_all(self.repo, "dx work")
        self.dx_blob_thing = git(self.repo, "rev-parse", f"{self.dx}:src/thing.cpp")
        self.shared_blob = git(self.repo, "rev-parse", f"{self.dx}:src/shared.h")
        # Vulkan branch: different byline for the same path, byte-identical
        # shared header (same blob, different commit history).
        git(self.repo, "checkout", "-q", "-b", "vk", self.base)
        write(self.repo, "src/thing.cpp",
              "// Thing module for the Vulkan test rig and its checks.\n"
              "// Author: VK Author (vk-1.0, Codex)\nint vk_thing;\n")
        write(self.repo, "src/shared.h",
              "#pragma once\n// Shared header for both test rigs and checks.\n"
              "// Author: Shared Author (shared-1.0, Codex)\n")
        write(self.repo, "src/internal.cpp",
              '#include "x.h"\n\nstatic void f()\n{\n'
              "    // Unless a substitute handle has been specified, create a\n"
              "    // window to render into for this internal step\n}\n"
              "int vk_internal;\n")
        write(self.repo, "docs/CODE-INDEX.csv", "vk generated index\n")
        write(self.repo, "docs/custom-index.csv", "vk custom index\n")
        self.vk = commit_all(self.repo, "vk work")
        self.assertEqual(self.shared_blob,
                         git(self.repo, "rev-parse", f"{self.vk}:src/shared.h"))

    def tearDown(self):
        self.tmp.cleanup()

    def credits_csv(self):
        path = Path(self.tmp.name, "CREDITS.csv")
        rows = [
            dict(record_id="C1", path="src/thing.cpp", source_commit=self.dx,
                 source_blob=self.dx_blob_thing, identity_verbatim="DX Author.",
                 role_keyword="Author", verbatim_line="", tier="", section="",
                 manifest="", manifest_sha256="", status_at_published="",
                 in_old_page="", source_url=""),
            dict(record_id="C2", path="src/thing.cpp", source_commit=self.vk,
                 source_blob=git(self.repo, "rev-parse", f"{self.vk}:src/thing.cpp"),
                 identity_verbatim="VK Author.", role_keyword="Author",
                 verbatim_line="", tier="", section="", manifest="",
                 manifest_sha256="", status_at_published="", in_old_page="",
                 source_url=""),
            # Shared credit sourced only from DX; Vulkan proves the same blob.
            dict(record_id="C3", path="src/shared.h", source_commit=self.dx,
                 source_blob=self.shared_blob,
                 identity_verbatim="Shared Credit (shared-2.0, Codex).",
                 role_keyword="", verbatim_line="", tier="", section="",
                 manifest="", manifest_sha256="", status_at_published="",
                 in_old_page="", source_url=""),
            # Sentence fragment: rejected on every backend.
            dict(record_id="C4", path="src/thing.cpp", source_commit=self.dx,
                 source_blob=self.dx_blob_thing,
                 identity_verbatim="DX Author: when every image is held "
                                   "and a new one finds no room",
                 role_keyword="", verbatim_line="", tier="", section="",
                 manifest="", manifest_sha256="", status_at_published="",
                 in_old_page="", source_url=""),
        ]
        fields = list(rows[0])
        with path.open("w", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=fields)
            writer.writeheader()
            writer.writerows(rows)
        return path

    def generate(self, grouped=None, exclude_paths=()):
        if grouped is None:
            grouped, _dropped = gen.load_credits_csv(self.credits_csv())
        return gen.generate(self.repo, {"DX12": self.dx, "Vulkan": self.vk},
                            self.base, grouped, exclude_paths)

    def test_backend_aware_authors(self):
        grouped, dropped = gen.load_credits_csv(self.credits_csv())
        self.assertEqual(dropped["false-positive"], 1, dropped)
        rows, issues, _stats, audit = self.generate(grouped)
        by_key = {(r["path"], r["backend"]): r for r in rows}
        dx = by_key[("src/thing.cpp", "DX12")]["author"]
        vk = by_key[("src/thing.cpp", "Vulkan")]["author"]
        self.assertIn("DX Author", dx)
        self.assertNotIn("VK Author", dx)
        self.assertIn("VK Author", vk)
        self.assertNotIn("DX Author", vk)
        self.assertTrue(dx.startswith("Author:"), dx)
        self.assertIn("Shared Credit",
                      by_key[("src/shared.h", "DX12")]["author"])
        self.assertIn("Shared Credit",
                      by_key[("src/shared.h", "Vulkan")]["author"])
        self.assertGreaterEqual(audit["accepted-by-same-blob"], 1, audit)
        self.assertGreaterEqual(audit["rejected-no-backend-proof"], 1, audit)
        for row in rows:
            self.assertNotIn(COMMITTER, row["author"])
            self.assertNotIn("@", row["author"])
            self.assertNotIn("@", row["description"])
        for backend in ("DX12", "Vulkan"):
            self.assertEqual(
                by_key[("src/internal.cpp", backend)]["description"], "")
        self.assertTrue(any(e["path"] == "src/internal.cpp" for e in issues))

    def test_generated_csv_is_not_self_indexed(self):
        rows, _issues, _stats, _audit = self.generate(grouped={})
        paths = {row["path"] for row in rows}
        self.assertNotIn("docs/CODE-INDEX.csv", paths)
        self.assertIn("docs/custom-index.csv", paths)
        rows, _issues, _stats, _audit = self.generate(
            grouped={}, exclude_paths={"docs/custom-index.csv"})
        paths = {row["path"] for row in rows}
        self.assertNotIn("docs/CODE-INDEX.csv", paths)
        self.assertNotIn("docs/custom-index.csv", paths)

    def test_single_output_and_byte_check(self):
        out = Path(self.tmp.name, "public", "docs", "CODE-INDEX.csv")
        args = ["--repo", str(self.repo), "--out", str(out),
                "--credits-csv", str(self.credits_csv()),
                "--upstream", self.base, "--main", self.dx,
                "--dx12", self.dx, "--vulkan", self.dx]
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gen.main(args), 0)
        self.assertEqual(list(out.parent.iterdir()), [out])
        payload = out.read_bytes()
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gen.main(args + ["--check"]), 0)
        self.assertEqual(out.read_bytes(), payload)
        self.assertEqual(list(out.parent.iterdir()), [out])
        out.write_bytes(b"stale\n")
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gen.main(args + ["--check"]), 1)
        self.assertEqual(list(out.parent.iterdir()), [out])


class ScopedCommentTests(unittest.TestCase):
    def test_scope_inventory(self):
        self.assertEqual(len(gen.COMMENT_SCOPES), 56)
        anchored_versions = sum(len(backends) for backends, _anchors
                                in gen.COMMENT_SCOPES.values())
        self.assertEqual(anchored_versions, 73)
        placeholder_versions = {
            ("ogsr_engine/Layers/xrRenderPC_R4/level_model_images.h", "DX12"),
            ("ogsr_engine/Layers/xrRenderPC_R4/level_model_images.h", "Vulkan"),
            ("ogsr_engine/Layers/xrRenderPC_R4/level_sequence_files.h", "Vulkan"),
        }
        self.assertEqual(anchored_versions + len(placeholder_versions), 76)
        for path, _backend in placeholder_versions:
            self.assertNotIn(path, gen.COMMENT_SCOPES)

    def test_shader_scope_ignores_raw_string_and_other_backend(self):
        path = "ogsr_engine/Include/level_post_blur_shader.h"
        data = (b"#pragma once\nnamespace level_post_blur_shader\n{\n"
                b"// Port of ogsr_blur.ps using shared screenspace helpers.\n"
                b"// PSMain derives UVs and filters sixteen source texels.\n"
                b"inline constexpr char source[] = R\"(\n"
                b"// inline constexpr char source[] = R\"(fake\n"
                b")\";\n}\n")
        for backend in ("DX12", "Vulkan"):
            lines, credits, problems = gen.scoped_comment_lines(data, path, backend)
            self.assertEqual(problems, [])
            self.assertEqual(credits, [])
            description, problem = gen.build_description(lines, path)
            self.assertTrue(description.startswith("Port of ogsr_blur.ps"), problem)
        self.assertEqual(gen.scoped_comment_lines(data, path, "main"),
                         (None, [], []))

    def test_namespace_scope_ignores_closing_comment(self):
        path = "ogsr_engine/xrGame/ImmersionReplay.h"
        data = (b"#pragma once\nclass CLevel;\n"
                b"// Implemented on the game thread with a fixed replay clock.\n"
                b"// Reference mode aligns the simulation and recording inputs.\n"
                b"namespace ImmersionReplay\n{\n}\n"
                b"} // namespace ImmersionReplay\n")
        lines, _credits, problems = gen.scoped_comment_lines(data, path, "DX12")
        self.assertEqual(problems, [])
        self.assertTrue(lines[0].startswith("Implemented on the game thread"))

    def test_scope_fails_closed(self):
        path = "ogsr_engine/Include/r4_stationary.h"
        cases = {
            "anchor-missing": b"#pragma once\n",
            "anchor-ambiguous": (
                b"// C++17 inline storage is shared by engine libraries.\n"
                b"inline unsigned startFrame = 0;\n"
                b"// C++17 inline storage is shared by engine libraries.\n"
                b"inline unsigned startFrame = 1;\n"),
            "anchor-not-adjacent": (
                b"// C++17 inline storage is shared by engine libraries.\n\n"
                b"inline unsigned startFrame = 0;\n"),
        }
        for expected, data in cases.items():
            with self.subTest(expected=expected):
                lines, _credits, problems = gen.scoped_comment_lines(
                    data, path, "DX12")
                self.assertIsNone(lines)
                self.assertEqual(problems, [expected])
        arbitrary = (b"static void f()\n{\n"
                     b"    // An arbitrary local remark with enough words.\n"
                     b"    int value = 0;\n}\n")
        self.assertEqual(gen.scoped_comment_lines(arbitrary, "src/internal.cpp", "DX12"),
                         (None, [], []))

    def test_placeholder_rule(self):
        accepted = [
            "Filesystem lookup of UI texture sequences and mask placeholder choices.",
            "A missing file resolves to R4's placeholder texture and is logged once.",
            "A missing file resolves to R4's placeholder (level_texture::textureFileName) and is logged once.",
            "Missing textures resolve to a fallback placeholder image for the level.",
            "CPU DDS resolver for animated surface images. Missing files take R4's placeholder (see resolve) rather than returning nullptr.",
            "Missing textures use placeholders as fallbacks for the requested images.",
        ]
        for text in accepted:
            with self.subTest(accepted=text):
                description, problem = gen.build_description([text], "x/textures.h")
                self.assertTrue(description, problem)
        rejected = [
            "Placeholder texture description for this module.",
            "This module is a placeholder for texture lookup and fallback images.",
            "Texture placeholder prose with enough words to look descriptive.",
            "TODO placeholder texture fallback for missing images.",
            "Lorem placeholder texture fallback for missing images.",
            "This header is a placeholder with enough words but no asset contract.",
            "These are placeholders, not paths to use literally. Replace them and use different checkouts.",
        ]
        for text in rejected:
            with self.subTest(rejected=text):
                description, problem = gen.build_description([text], "x/textures.h")
                self.assertIsNone(description)
                self.assertEqual(problem, "header-is-placeholder")

    def test_credit_fragment_guards(self):
        body, inline = gen.split_inline_credit(
            "Release diagnostic, authored by GPT-6.1 Terra. The caller selects frames")
        self.assertEqual(body, "Release diagnostic. The caller selects frames")
        self.assertEqual(inline, "Author: GPT-6.1 Terra")
        description, problem = gen.build_description(
            [body + " for every context and frame."], "x/r4_twin.h")
        self.assertTrue(description, problem)
        self.assertNotIn("GPT", description)
        fragment, reason = gen.build_description(
            ["Release diagnostic authored by GPT-6.1 Terra for frame captures."],
            "x/r4_twin.h")
        self.assertIsNone(fragment)
        self.assertEqual(reason, "header-is-credit-fragment")


def source_comments(text):
    import textwrap
    return textwrap.dedent(text).lstrip().encode("utf-8")


class LogicalCreditAndDescriptionTests(unittest.TestCase):
    def test_five_residual_credit_patterns(self):
        particle = source_comments("""
            #pragma once
            // N7 M4 particle producer. Runs immediately after the wallmark harvest at
            // the exact -level_fx gate. It passively observes the three live forward
            // graphs and expands accepted sprite particles into CPU vertices only.
            // Particle producer by MAI Code 2 (GitHub Copilot, T3 Code).
            // OGSR optional distortion handling by GPT-6.3 Astra (Codex).
        """)
        expected = (
            "N7 M4 particle producer. Runs immediately after the wallmark harvest at "
            "the exact -level_fx gate. It passively observes the three live forward "
            "graphs and expands accepted sprite particles into CPU vertices only."
        )
        path = "ogsr_engine/Layers/xrRenderPC_R4/level_particle_bridge.h"
        for backend in ("DX12", "Vulkan"):
            with self.subTest(path=path, backend=backend):
                header, _credits = gen.header_lines(particle, ".h")
                description, problem = gen.build_description(header, path)
                self.assertEqual("", problem)
                self.assertEqual(expected, description)
                self.assertNotIn("MAI Code", description)
                self.assertNotIn("GitHub", description)

        device_header = source_comments("""
            #include "stdafx.h"

            // N4.2 ABI 5 surface export gate by Amazon Ergo 1.0 (Bedrock US),
            // model ID us.amazon.ergo-1.0, provider amazon-bedrock, December 2026.
            // N4.3 ABI 6 treeFrame export gate by Amazon Ergo 1.0 (model ID:
            // us.amazon.ergo-1.0; provider: amazon-bedrock), 14 December 2026.
            // AI-Model: Amazon Ergo 1.0 (us.amazon.ergo-1.0; amazon-bedrock).
            #include "render.h"
        """)
        header, _credits = gen.header_lines(device_header, ".cpp")
        self.assertIsNone(header)
        device_scope = source_comments("""
            #include "stdafx.h"

            // Owns the engine-facing Vulkan window and device lifecycle, including the published video mode strings.
            class VkDeviceRender final : public IRenderDeviceRender
        """)
        path = "ogsr_engine/xr_3da/Device_create.cpp"
        scoped, _credits, problems = gen.scoped_comment_lines(
            device_scope, path, "Vulkan"
        )
        self.assertEqual([], problems)
        description, problem = gen.build_description(scoped, path)
        self.assertEqual("", problem)
        self.assertEqual(
            "Owns the engine-facing Vulkan window and device lifecycle, including "
            "the published video mode strings.",
            description,
        )

        lighting = source_comments("""
            // deferred_lighting.cpp — N7 M1 deferred-lighting pass implementation.
            // Author: GLM 5.3 Flash (Z.AI, T3 Code), 14 December 2026.
            // AI-Model: GLM 5.3 Flash (glm-5.3-flash, z.ai).
            // N71LightJoint revision by Gemini 4 Hydrogen (Medium) (gemini-4-hydrogen,
            // Google Antigravity in T3 Code), 15 December 2026: 2*Ui::slotCount UBO pool
            // size (accumSet + resolveSet per slot) and VK_ATTACHMENT_LOAD_OP_DONT_CARE
            // for both full-overwrite PSDisplay passes while keeping LOAD for Accum/Scene.
            // N71Preflight revision by GLM 5.3 Flash (glm-5.3-flash, Z.AI, T3 Code),
            // 15 December 2026: one internal rebuildLighting() helper reconstructs the
            // packet's light stream and direct terms before acquire. Same credits as
            // deferred_lighting.h: briefs by GPT-6.3 Astra (Codex);
            // frozen deferred HLSL by Muse Spark 1.3 (T3 Code harness); SPIR-V generation
            // by compile_deferred.py (GLM-5.3-flash (T3 Code), worker N71Shaders) after
            // the N7 shader-reuse experiment in https://example.invalid/N7; LightTargets,
            // vkwsi, ABI 12 packet, flat UI and buffer helper credits as listed there.
            // DX12 provenance: shape checks, validation order, 288-byte constants fill,
            // 64 KiB raw light-word table and the exact Accum -> Resolve -> Display order.
            // Vulkan register mapping follows the pinned deferred reflection in
            // compile_deferred.py: constant buffers keep bindings 0..3.
            #include "deferred_lighting.h"
        """)
        path = "tools/renderer_research/nativevk/game/deferred_lighting.cpp"
        header, _credits = gen.header_lines(lighting, ".cpp")
        description, problem = gen.build_description(header, path)
        self.assertEqual("", problem)
        self.assertTrue(description.startswith("N7 M1 deferred-lighting pass implementation."))
        self.assertIn("DX12 provenance: shape checks", description)
        self.assertIn("Vulkan register mapping follows", description)
        for fragment in (
            "Antigravity", "Gemini", "GLM", "GPT", "Muse", "T3 Code",
            "credits as listed", "LightTargets", ". the N7 shader-reuse",
        ):
            self.assertNotIn(fragment, description)
        self.assertTrue(description.endswith("."))
        self.assertEqual(0, gen.parenthesis_depth(description))

        weather = source_comments("""
            // deferred_weather.cpp - N7 M1 native weather pass implementation.
            // Author: GLM 5.3 Flash (Z.AI, T3 Code), 14 December 2026.
            // AI-Model: GLM 5.3 Flash (glm-5.3-flash, z.ai).
            // N71WeatherPass2 revision by Gemini 4 Hydrogen (gemini-4-hydrogen, Google
            // Antigravity in T3 Code), 14 December 2026: preflighted staging arena and
            // cache capacity, rehash on cache hits, 16-byte/BC-aligned staging slices,
            // pin-before-evict, optional-backed serial 0 / max-serial tracking,
            // exception-safe upload/cache cleanup, and VSSky module + cache destruction
            // fixes.
            // N71LightJoint revision by Gemini 4 Hydrogen (Medium) (gemini-4-hydrogen,
            // Google Antigravity in T3 Code), 15 December 2026: remove unused vertex
            // attribute location 1 from VSCloud pipeline state per shader reflection.
            // DX12 provenance preserved: constants, sampler state, blending, upload
            // shape and graph follow r5_native_weather.h (Muse Spark 1.3, T3 Code
            // harness) reached through git show only;
            // the shader entry names, bindings and 256-byte WeatherConstants layout
            // follow compile_deferred.py and the generated game_deferred_spv.h.
            #include "deferred_weather.h"
        """)
        path = "tools/renderer_research/nativevk/game/deferred_weather.cpp"
        header, _credits = gen.header_lines(weather, ".cpp")
        description, problem = gen.build_description(header, path)
        self.assertEqual("", problem)
        self.assertTrue(description.startswith("N7 M1 native weather pass implementation."))
        self.assertIn("DX12 provenance preserved: constants", description)
        for fragment in (
            "Antigravity", "Gemini", "Google", "GLM", "Muse", "T3 Code",
        ):
            self.assertNotIn(fragment, description)
        self.assertTrue(description.endswith("."))
        self.assertEqual(0, gen.parenthesis_depth(description))

    def test_flag_bearing_descriptions_survive_but_commands_do_not(self):
        accepted = [
            (
                "Why -n7_interactive is refused, std only.",
                "ogsr_engine/Include/level_interactive_args.h",
            ),
            (
                "Opt-in -r4_level_inventory side records for actual dynamic submissions.",
                "ogsr_engine/Layers/xrRenderPC_R4/r4_dynamic_inventory.h",
            ),
            (
                "Compares -r5_vis_digest lines of two runs: R4 against native hybrid.",
                "tools/renderer_research/audit/vis_compare.py",
            ),
            (
                "frozen12 --indirect slot manifest (Phase 4 GPU-driven static draws).",
                "tools/renderer_research/frozen/indirect12.h",
            ),
            (
                "Offline -level_ui capture verifier (N6 M4 worker E).",
                "tools/renderer_research/level_ui/level_ui.py",
            ),
        ]
        for text, path in accepted:
            with self.subTest(accepted=path):
                description, problem = gen.build_description([text], path)
                self.assertEqual("", problem)
                self.assertEqual(text, description)

        description, problem = gen.build_description(
            ["score_v5.py --limits, on the synthetic runs of test_score_v5."],
            "tools/vulkan_research/test_score_v6.py",
        )
        self.assertIsNone(description)
        self.assertEqual("header-is-usage-fragment", problem)

    def test_inline_credit_preserves_descriptive_prefix(self):
        header = source_comments("""
            // ss_manowar in the native presentation path: mask, mask blur, two generation passes and the term
            // the grade and bloom map composite. Author: Claude Sonnet 5.6 (claude-sonnet-5-6)
            #include "r5_native_light_targets.h"
        """)
        path = "ogsr_engine/Layers/xrRenderDX10/r5_native_post_manowar.h"
        lines, _credits = gen.header_lines(header, ".h")
        description, problem = gen.build_description(lines, path)
        self.assertEqual("", problem)
        self.assertIn("and the term the grade and bloom map composite.", description)
        self.assertNotIn("Author", description)
        self.assertNotIn("Claude", description)
        self.assertTrue(description.endswith("composite."))

    def test_markdown_links_do_not_become_navigation_summaries(self):
        navigation = [
            "[Checklist](https://example.invalid/checklist) · [Plan](https://example.invalid/plan)",
            "",
            "## M1 scope",
            "Actual file contract with enough technical detail for readers.",
        ]
        self.assertEqual(
            ["Actual file contract with enough technical detail for readers."],
            gen.markdown_description(navigation),
        )
        trailing = gen.markdown_description([
            "Start with the index. R4 is the default renderer. "
            "[Frozen guide](https://example.invalid/frozen)"
        ])
        self.assertEqual(["Start with the index. R4 is the default renderer."], trailing)
        ordinary = gen.markdown_description([
            "Read the [guide](https://example.invalid/guide) for details."
        ])
        self.assertEqual(["Read the guide for details."], ordinary)

    def test_fragment_and_private_candidates_fall_back_or_fail_closed(self):
        summary = "Water pixels per captured frame with deterministic rows."
        description, problem = gen.build_description(
            [summary + " usage: water_pixels.py <level.geom> <capture folder> [...]"],
            "tools/vulkan_research/pond/water_pixels.py",
        )
        self.assertEqual("", problem)
        self.assertEqual(summary, description)

        description, problem = gen.build_description(
            [summary + " Paths under src/internal are implementation details."],
            "tools/vulkan_research/pond/water_pixels.py",
        )
        self.assertEqual("", problem)
        self.assertEqual(summary, description)

        description, problem = gen.build_description(
            [summary + " State follows /home/example/fixture.h at the pinned revision."],
            "tools/vulkan_research/pond/water_pixels.py",
        )
        self.assertEqual("", problem)
        self.assertEqual(summary, description)

        description, problem = gen.build_description(
            ["State follows /home/example/fixture.h at the pinned revision."],
            "tools/vulkan_research/pond/water_pixels.py",
        )
        self.assertIsNone(description)
        self.assertEqual("header-has-private-value", problem)

    def test_explicit_command_forms_and_copyright_are_rejected(self):
        summary = "Portable fixture checks with deterministic caller-owned rows."
        commands = [
            " Run: python -B tools/vulkan_research/moving_test.py",
            " Compile with: dxc -spirv -fvk-use-dx-layout",
            " Optional dataset check: visibility_vk_logic_test [<visibility-inputs>/tree]",
            " r5_shaders make <file.bin> <list.txt> <source root>",
        ]
        for command in commands:
            with self.subTest(command=command):
                description, problem = gen.build_description(
                    [summary + command], "tools/renderer_research/checks.py"
                )
                self.assertEqual("", problem)
                self.assertEqual(summary, description)

        description, problem = gen.build_description(
            ["/* coherent noise function over 1, 2 or 3 dimensions */ "
             "/* (copyright Ken CPerlinNoise) */"],
            "ogsr_engine/xr_3da/perlin.cpp",
        )
        self.assertIsNone(description)
        self.assertEqual("header-is-credit-fragment", problem)

    def test_complete_sentence_prefix_and_fail_closed(self):
        sentence = "Portable contract for replay fixtures with deterministic caller-owned rows. "
        description, problem = description_from_header(
            [sentence * 14 + "Trailing unfinished clause"],
            "fixtures.h",
            ".h",
        )
        self.assertEqual("", problem)
        self.assertLessEqual(len(description), gen.DESCRIPTION_LIMIT)
        self.assertTrue(description.startswith(sentence))
        self.assertTrue(description.endswith("rows."))
        self.assertNotIn("Trailing unfinished", description)
        self.assertNotIn("...", description)

        description, problem = description_from_header(
            ["unterminated words " * 100], "fixtures.h", ".h"
        )
        self.assertIsNone(description)
        self.assertEqual("header-has-no-complete-prefix", problem)

    def test_url_functions_intervals_and_paths_survive(self):
        cases = [
            (
                ["Display chain (https://example.invalid/N7). Caller owns targets."],
                "Display chain. Caller owns targets.",
            ),
            (
                ["Hash() and TimerAsync() keep caller ownership."],
                "Hash() and TimerAsync() keep caller ownership.",
            ),
            (
                [
                    "Per-level immutable texture set. Uploads seal the dense id range "
                    "[0, count) before reads."
                ],
                "Per-level immutable texture set. Uploads seal the dense id range "
                "[0, count) before reads.",
            ),
            (
                ["See ../../visibility/cull.hlsl for the fixture format."],
                "See ../../visibility/cull.hlsl for the fixture format.",
            ),
        ]
        for lines, expected in cases:
            with self.subTest(expected=expected):
                description, problem = description_from_header(lines, "widget.h", ".h")
                self.assertEqual("", problem)
                self.assertEqual(expected, description)
                self.assertEqual(0, gen.parenthesis_depth(description))

    def test_misleading_fragments_and_powershell_directives(self):
        cases = [
            ("usage: pytest -q to validate every renderer fixture.", "header-is-usage-fragment"),
            ("Paths under src/internal are implementation details.", "header-is-path-fragment"),
            ("Microsoft Visual C++ generated resource script.", "header-is-boilerplate"),
            (
                "Implementation of the D3D11 timestamp collector declared in timestamp_collector.h.",
                "header-is-name-echo",
            ),
            (
                "test_score_v6.py on 2026-12-15 writes score output.",
                "header-is-name-echo",
            ),
        ]
        for text, expected in cases:
            with self.subTest(text=text):
                description, problem = description_from_header([text], "sample.cpp", ".cpp")
                self.assertIsNone(description)
                self.assertEqual(expected, problem)

        header, credits = gen.header_lines(
            source_comments("""
                #requires -Version 7.0
                # Historical opaque control only. PowerShell 7.
            """),
            ".ps1",
        )
        self.assertEqual([], credits)
        self.assertEqual(["Historical opaque control only. PowerShell 7."], header)
        description, problem = description_from_header(
            header, "Invoke-GaDiagnostic.ps1", ".ps1"
        )
        self.assertEqual("", problem)
        self.assertEqual("Historical opaque control only. PowerShell 7.", description)

    def test_embedded_credit_parenthetical_is_removed(self):
        description, problem = description_from_header(
            [
                "Opt-in raw attachment dump for comparisons (Claude Sonnet 5.5). "
                "Diagnostic only."
            ],
            "dump.h",
            ".h",
        )
        self.assertEqual("", problem)
        self.assertEqual("Opt-in raw attachment dump for comparisons. Diagnostic only.", description)

    def test_role_preserving_author_deduplication(self):
        entries = [
            "Author: Example Author",
            "author: Example Author",
            "AI-Model: Example Author",
            "Example Author",
            "AI-Model: Amazon Ergo",
            "AI-Model: Amazon Ergo 1.0 (provider)",
        ]
        self.assertEqual(
            [
                "Author: Example Author",
                "AI-Model: Example Author",
                "AI-Model: Amazon Ergo",
                "AI-Model: Amazon Ergo 1.0 (provider)",
            ],
            gen.deduplicate_authors(entries),
        )

    def test_new_main_declaration_scope_fails_closed(self):
        path = "ogsr_engine/xrGame/ImmersionReplay.h"
        data = source_comments("""
            #pragma once
            class CLevel;
            // Implemented on the game thread with a fixed replay clock.
            // Reference mode aligns the simulation and recording inputs.
            namespace ImmersionReplay
            {
            }
        """)
        lines, _credits, problems = gen.scoped_comment_lines(data, path, "main")
        self.assertEqual([], problems)
        description, problem = gen.build_description(lines, path)
        self.assertEqual("", problem)
        self.assertTrue(description.startswith("Implemented on the game thread"))

        ambiguous = data + source_comments("""
            // A second namespace anchor must reject the whole scope.
            namespace ImmersionReplay
            {
            }
        """)
        _lines, _credits, problems = gen.scoped_comment_lines(ambiguous, path, "main")
        self.assertIn("anchor-ambiguous", problems)

        non_adjacent = data.replace(b"inputs.\nnamespace", b"inputs.\n\nnamespace")
        _lines, _credits, problems = gen.scoped_comment_lines(non_adjacent, path, "main")
        self.assertIn("anchor-not-adjacent", problems)

        dx12_path = "ogsr_engine/Layers/xrRenderDX10/r5_native_level_draw.h"
        dx12_data = source_comments("""
            // Diagnostic submission for native level drawing and checks.
            class LevelDiagnostic
        """)
        self.assertEqual(
            gen.scoped_comment_lines(dx12_data, dx12_path, "main"),
            (None, [], []),
        )


class DescriptionAndSchemaTests(unittest.TestCase):
    def test_description_rejects(self):
        desc, reason = gen.build_description(
            ["Unless a substitute handle has been specified, create a "
             "window to render into for this internal step"],
            "src/Device_Initialize.cpp")
        self.assertIsNone(desc)
        self.assertEqual(reason, "header-is-narrow-internal")
        desc, reason = gen.build_description(["device initialize"],
                                             "src/Device_Initialize.cpp")
        self.assertIsNone(desc)
        self.assertIn(reason, ("header-is-name-echo", "header-too-short"))
        self.assertIsNone(gen.format_credit_entry(
            "Claude Sonnet 5.6: when every image is held and a new one "
            "finds no room", ""))
        self.assertIsNone(gen.format_credit_entry(
            "Claude Sonnet 5.6): VS shadow model influences, a flat colour", ""))
        self.assertIsNone(gen.clean_author_entry(
            "Author: the grade and bloom map composite"))
        self.assertIsNone(gen.clean_author_entry(
            "GPT-6.3 Astra (Codex) and developed by Claude Opus 5.6 "
            "and Claude Sonnet 5.6"))
        self.assertIsNone(gen.clean_author_entry(
            "Author: Amazon Ergo 1.0 (; provider: amazon-bedrock)"))
        valid_model_id = ("AI-Model: Amazon Ergo 1.0 (Bedrock US; "
                          "us.amazon.ergo-1.0; amazon-bedrock)")
        self.assertEqual(gen.clean_author_entry(valid_model_id), valid_model_id)
        desc, reason = gen.build_description(
            ["interface for the CDetailManager class."], "src/DetailManager.h")
        self.assertIsNone(desc)
        self.assertEqual(reason, "header-is-name-echo")

    def test_role_normalization(self):
        self.assertEqual(gen.format_credit_entry("Author GPT-6.3 Astra", "Author"),
                         "Author: GPT-6.3 Astra")
        self.assertEqual(gen.format_credit_entry("Author: Example Dev", "Author"),
                         "Author: Example Dev")
        self.assertEqual(gen.role_entry("Example Dev", ""), "Example Dev")

    def test_credit_beyond_published_cutoff_does_not_drop_summary(self):
        header = [
            "File summary for the widget pipeline. "
            + "Bounded frame behavior keeps caller ownership. " * 12,
            "Author: GPT-6.1 Terra.",
        ]
        description, problem = gen.build_description(header, "x/widget.h")
        self.assertTrue(description, problem)
        self.assertNotIn("GPT", description)
        self.assertLessEqual(len(description), gen.DESCRIPTION_LIMIT)
        self.assertTrue(description.endswith("."), description)
        self.assertNotIn("...", description)

    def test_placeholder_beyond_published_cutoff_does_not_drop_summary(self):
        header = [
            "Light accumulation for the live lights of one view. "
            + "Bounded shadow behavior keeps the receiver contract. " * 12,
            "These are placeholders, not paths to use literally.",
        ]
        description, problem = gen.build_description(header, "x/lights.h")
        self.assertTrue(description, problem)
        self.assertNotIn("placeholder", description.lower())
        self.assertLessEqual(len(description), gen.DESCRIPTION_LIMIT)
        self.assertTrue(description.endswith("."), description)

    def test_csv_schema_exact(self):
        self.assertEqual(gen.FIELDS, ["path", "backend", "new or changed",
                                      "description", "author"])
        payload = gen.csv_bytes(
            [{"path": "a/b.h", "backend": "DX12", "new or changed": "new",
              "description": "x", "author": "y"}], gen.FIELDS)
        header = payload.decode().splitlines()[0]
        self.assertEqual(header, "path,backend,new or changed,description,author")
        self.assertEqual(io.StringIO(payload.decode()).readline().strip(), header)

    def test_final_import_layout(self):
        self.assertEqual(Path(gen.__file__).resolve().parent.name, "tools")
        self.assertEqual(Path(gen.__file__).resolve().parent.parent,
                         Path(__file__).resolve().parents[1])


class EquivalenceReuseTests(unittest.TestCase):
    def candidate(self):
        recipient = b"// recipient\nint value() { return 1; }\n"
        donor = b"/* donor */\nint value(){return 1;}\n"
        description = "Synthetic fixture declarations for replay tests with deterministic rows."
        candidate = {
            "path": "ogsr_engine/Include/fixture.h",
            "backend": "main",
            "pin": "recipient-pin",
            "blob": hashlib.sha256(recipient).hexdigest(),
            "donor_backend": "Vulkan",
            "donor_path": "tools/renderer_research/nativevk/fixture.h",
            "donor_pin": "donor-pin",
            "donor_blob": hashlib.sha256(donor).hexdigest(),
            "normalized": gen.normalized_code_sha256(recipient, ".h"),
            "description": description,
        }
        return candidate, recipient, donor, description

    def test_exact_equivalence_and_pin_fail_closed(self):
        candidate, recipient, donor, wording = self.candidate()
        description, reason = gen.equivalence_reuse_description(
            candidate, recipient, donor, "recipient-pin", "donor-pin", wording
        )
        self.assertEqual(wording, description)
        self.assertEqual("", reason)

        description, reason = gen.equivalence_reuse_description(
            candidate, recipient, donor, "future-recipient", "donor-pin", wording
        )
        self.assertIsNone(description)
        self.assertEqual("reuse-pin-mismatch", reason)
        description, reason = gen.equivalence_reuse_description(
            candidate, recipient, donor, "recipient-pin", "future-donor", wording
        )
        self.assertIsNone(description)
        self.assertEqual("reuse-pin-mismatch", reason)

    def test_blob_code_wording_and_guard_tampering(self):
        candidate, recipient, donor, wording = self.candidate()
        cases = []

        changed_recipient = recipient + b" "
        cases.append((candidate, changed_recipient, donor, wording, "reuse-recipient-blob-mismatch"))
        cases.append((candidate, recipient, donor + b" ", wording, "reuse-donor-blob-mismatch"))

        changed_donor = b"int value(){return 2;}\n"
        changed_code = dict(candidate)
        changed_code["donor_blob"] = hashlib.sha256(changed_donor).hexdigest()
        cases.append((changed_code, recipient, changed_donor, wording, "reuse-code-mismatch"))
        cases.append((candidate, recipient, donor, "Different wording.", "reuse-wording-mismatch"))

        changed_guard = dict(candidate)
        changed_guard["description"] = "Placeholder texture description for this module."
        changed_guard["donor_description"] = changed_guard["description"]
        cases.append(
            (changed_guard, recipient, donor, changed_guard["description"], "reuse-guard-rejected")
        )

        for current, recipient_data, donor_data, donor_wording, expected in cases:
            with self.subTest(expected=expected):
                description, reason = gen.equivalence_reuse_description(
                    current,
                    recipient_data,
                    donor_data,
                    "recipient-pin",
                    "donor-pin",
                    donor_wording,
                )
                self.assertIsNone(description)
                self.assertEqual(expected, reason)

    def test_python_normalization_ignores_docstrings_only(self):
        first = b'"""Module docs."""\n\ndef f(value):\n    """Function docs."""\n    return value + 1\n'
        second = b'"""Different docs."""\n\ndef f(value):\n    """Other docs."""\n    return value+1\n'
        self.assertEqual(
            gen.normalized_code_sha256(first, ".py"),
            gen.normalized_code_sha256(second, ".py"),
        )
        changed = second.replace(b"value+1", b"value+2")
        self.assertNotEqual(
            gen.normalized_code_sha256(first, ".py"),
            gen.normalized_code_sha256(changed, ".py"),
        )



class VerifiedToolsScopeTests(unittest.TestCase):
    def assert_scope(self, path, backends, anchors, declarations, expected):
        self.assertEqual(gen.COMMENT_SCOPES[path], (backends, tuple(anchors)))
        data = ("#pragma once\n" + "\n".join(
            comment + "\n" + declaration
            for comment, declaration in declarations) + "\n").encode("utf-8")
        for backend in backends:
            with self.subTest(path=path, backend=backend):
                lines, credits, problems = gen.scoped_comment_lines(data, path, backend)
                self.assertEqual([], problems)
                self.assertEqual([], credits)
                description, problem = gen.build_description(lines, path)
                self.assertEqual("", problem)
                self.assertEqual(expected, description)
        for backend in ("DX12", "Vulkan", "main"):
            if backend not in backends:
                self.assertEqual(gen.scoped_comment_lines(data, path, backend),
                                 (None, [], []))

    def test_verified_tools_scopes(self):
        both = ("DX12", "Vulkan")
        vk = ("Vulkan",)
        self.assert_scope(
            "tools/renderer_research/copies/copies.h", both,
            (r"\bstruct\s+Record\b", r"\bstruct\s+Result\b",
             r"\bResult\s+account\s*\("),
            [
                ("// One historical copy-site record with its texture descriptors when issued.",
                 "struct Record { int key; };"),
                ("// Issued-copy count and read/write byte totals of a valid account.",
                 "struct Result { int error; };"),
                ("// Records for an invocation must be contiguous and in historical site order.\n"
                 "// submitted is an independent count of actual CopyResource submissions.",
                 "Result account(const Record* records, std::size_t count, std::uint64_t submitted) noexcept;"),
            ],
            "One historical copy-site record with its texture descriptors when issued. "
            "Issued-copy count and read/write byte totals of a valid account. "
            "Records for an invocation must be contiguous and in historical site order. "
            "submitted is an independent count of actual CopyResource submissions.")
        self.assert_scope(
            "tools/renderer_research/fixture/fixture.h", both,
            (r"\bstruct\s+Fixture\b", r"\bFixture\s+read\s*\(",
             r"\bvoid\s+validate\s*\(", r"\bvoid\s+write\s*\("),
            [
                ("// A whole fixture as its ordered records.",
                 "struct Fixture { int records; };"),
                ("// Read and validate one fixture; throws on any malformed record.",
                 "Fixture read(std::istream& input);"),
                ("// Validate record order, counts, references and draw ranges; throws.",
                 "void validate(const Fixture& fixture);"),
                ("// Validate, then write the fixture back in canonical text form.",
                 "void write(std::ostream& output, const Fixture& fixture);"),
            ],
            "A whole fixture as its ordered records. "
            "Read and validate one fixture; throws on any malformed record. "
            "Validate record order, counts, references and draw ranges; throws. "
            "Validate, then write the fixture back in canonical text form.")
        self.assert_scope(
            "tools/renderer_research/native12/fence_wait.h", both,
            (r"\binline\s+void\s+retire\s*\(",),
            [("// Retire one real D3D12 fence value (30 s wait) through retire_impl.",
              "inline void retire(ID3D12CommandQueue *queue, ID3D12Fence *fence) {")],
            "Retire one real D3D12 fence value (30 s wait) through retire_impl.")
        self.assert_scope(
            "tools/renderer_research/nativevk/device.h", vk,
            (r"\btemplate\s*<class\s+F>",),
            [("// Creates a validated Vulkan 1.3 device (dynamic rendering, synchronization\n"
              "// validation) and runs work on its graphics queue. fault \"validation-error\"\n"
              "// injects one message first. Throws when no suitable device or feature exists.",
              "template <class F>\nvoid withDevice(F work) {}")],
            "Creates a validated Vulkan 1.3 device (dynamic rendering, synchronization validation) "
            "and runs work on its graphics queue. fault \"validation-error\" injects one message first. "
            "Throws when no suitable device or feature exists.")
        self.assert_scope(
            "tools/renderer_research/nativevk/frozen_image.h", vk,
            (r"\btemplate\s*<class\s+Allocate,\s*class\s+Upload>",),
            [("// Creates a device-local image from the frozen texture and uploads every\n"
              "// mip/layer through upload; depth-stencil data is split per plane first.\n"
              "// sampled selects a sampled image, otherwise an attachment at w x h.",
              "template <class Allocate, class Upload>\nTarget uploadImage(Device d) {}")],
            "Creates a device-local image from the frozen texture and uploads every mip/layer "
            "through upload; depth-stencil data is split per plane first. sampled selects a "
            "sampled image, otherwise an attachment at w x h.")
        self.assert_scope(
            "tools/renderer_research/nativevk/game/buffers.h", vk,
            (r"\binline\s+uint32_t\s+memoryType\s*\(", r"\bstruct\s+MappedBuffer\b",
             r"\bvoid\s+flush\s*\(\s*\)\s*const",
             r"\bvoid\s+invalidate\s*\(\s*\)\s*const"),
            [
                ("// Prefers a compatible memory type with all requested extra flags, then falls back to the first type meeting the required flags.",
                 "inline uint32_t memoryType(const VkPhysicalDeviceMemoryProperties& properties, uint32_t valid,"),
                ("// Owns a persistently mapped buffer and its allocation. The caller must retire GPU access before replacing or freeing it.",
                 "struct MappedBuffer {"),
                ("// Makes writes to noncoherent mapped memory visible to the device.",
                 "void flush() const"),
                ("// Refreshes the CPU mapping for noncoherent memory after the GPU writes have retired.",
                 "void invalidate() const"),
            ],
            "Prefers a compatible memory type with all requested extra flags, then falls back "
            "to the first type meeting the required flags. Owns a persistently mapped buffer "
            "and its allocation. The caller must retire GPU access before replacing or freeing it. "
            "Makes writes to noncoherent mapped memory visible to the device. Refreshes the CPU "
            "mapping for noncoherent memory after the GPU writes have retired.")
        self.assert_scope(
            "tools/renderer_research/nativevk/game/display.cpp", vk,
            (r"\bProgramInfo\s+info\s*\(", r"\bstruct\s+DisplayPasses::State\b"),
            [
                ("// Selects the compiled shader pair and binding counts for a display operation.",
                 "ProgramInfo info(Program p)"),
                ("// Owns shared pipelines and separate descriptor pools and constants for in-flight slots.",
                 "struct DisplayPasses::State {"),
            ],
            "Selects the compiled shader pair and binding counts for a display operation. "
            "Owns shared pipelines and separate descriptor pools and constants for in-flight slots.")
        self.assert_scope(
            "tools/renderer_research/nativevk/game/flat.cpp", vk,
            (r"\bstruct\s+Flat::State\b",
             r"\bvoid\s+record\s*\(\s*const\s+vkwsi::Frame",
             r"\bvoid\s+finishAfterWait\s*\(\s*const\s+vkwsi::Frame"),
            [
                ("// Owns flat UI pipeline state, per-slot staging and a cache of reusable sampled images.",
                 "struct Flat::State {"),
                ("// Validates and records the UI frame using the retired slot's descriptor and upload storage.",
                 "void record(const vkwsi::Frame& frame, const level_ui::Frame& ui, level_ui::Result& result)"),
                ("// Checks the capture identity, then invalidates and copies the before and after readbacks.",
                 "void finishAfterWait(const vkwsi::Frame& frame, level_ui::Result& result)"),
            ],
            "Owns flat UI pipeline state, per-slot staging and a cache of reusable sampled images. "
            "Validates and records the UI frame using the retired slot's descriptor and upload storage. "
            "Checks the capture identity, then invalidates and copies the before and after readbacks.")
        self.assert_scope(
            "tools/renderer_research/reference11/replay.cpp", both,
            (r"\bint\s+main\s*\(\s*int\s+argc",),
            [("// Render the example scene; exit 0 oracle-clean, 1 on failure.",
              "int main(int argc, char **argv) {")],
            "Render the example scene; exit 0 oracle-clean, 1 on failure.")
        self.assert_scope(
            "tools/vulkan_research/test_flat_composition.cpp", vk,
            (r"\bint\s+main\s*\(\s*int\s+argc",),
            [("// Parses mutually exclusive negative modes, requires validation, runs BGRA/RGBA suites and guards, and rejects errors or fewer than 36 frames.",
              "int main(int argc, char** argv) {")],
            "Parses mutually exclusive negative modes, requires validation, runs BGRA/RGBA "
            "suites and guards, and rejects errors or fewer than 36 frames.")

    def test_verified_tools_scopes_fail_closed(self):
        copies = "tools/renderer_research/copies/copies.h"
        lines, _credits, problems = gen.scoped_comment_lines(
            b"#pragma once\n", copies, "DX12")
        self.assertIsNone(lines)
        self.assertEqual(["anchor-missing"] * 3, problems)

        device = "tools/renderer_research/nativevk/device.h"
        ambiguous = source_comments("""
            #pragma once
            // Creates a validated Vulkan 1.3 device with dynamic rendering.
            template <class F>
            void withDevice(F work) {}
            // Creates a validated Vulkan 1.3 device with dynamic rendering.
            template <class F>
            void withDevice(F work) {}
        """)
        lines, _credits, problems = gen.scoped_comment_lines(ambiguous, device, "Vulkan")
        self.assertIsNone(lines)
        self.assertEqual(["anchor-ambiguous"], problems)
        non_adjacent = source_comments("""
            #pragma once
            // Creates a validated Vulkan 1.3 device with dynamic rendering.

            template <class F>
            void withDevice(F work) {}
        """)
        lines, _credits, problems = gen.scoped_comment_lines(non_adjacent, device, "Vulkan")
        self.assertIsNone(lines)
        self.assertEqual(["anchor-not-adjacent"], problems)
        self.assertNotIn("tools/renderer_research/queries/timestamp_collector.cpp",
                         gen.COMMENT_SCOPES)
        self.assertNotIn("tools/vulkan_research/test_highlight_check.py",
                         gen.COMMENT_SCOPES)


if __name__ == "__main__":
    unittest.main()
