"""Build the R5 progress page. Written by gpt-6.2-sol."""

import argparse
from html import escape
import json
from pathlib import Path
from urllib.parse import urlsplit


DATA = Path(__file__).with_name("progress.json")
PHASE_IDS = tuple(f"N{number}" for number in range(9))
CHECKS_PER_PHASE = 4


def field(record, key, kind, path):
    name = f"{path}.{key}"
    if not isinstance(record, dict) or key not in record:
        raise ValueError(f"{name} is required")
    value = record[key]
    if type(value) is not kind or (kind is str and not value.strip()):
        raise ValueError(f"{name} must be a nonempty string" if kind is str
                         else f"{name} must be a {kind.__name__}")
    return value


def check_url(value, path):
    url = urlsplit(value)
    if url.scheme != "https" or not url.hostname:
        raise ValueError(f"{path} must be an HTTPS URL")


def validate(data):
    for key in ("byline", "intro", "next"):
        field(data, key, str, "progress")
    for key in ("repository", "archive", "migration"):
        check_url(field(data, key, str, "progress"), key)
    shared = field(data, "shared", dict, "progress")
    field(shared, "text", str, "shared")
    sources = field(shared, "sources", list, "shared")
    if len(sources) != 3 or any(not isinstance(url, str) for url in sources):
        raise ValueError("shared.sources must contain the migration, DX12 and Vulkan source URLs")
    pages = ("/docs/R5_MIGRATION_PLAN.md", "/docs/renderer/N8_M4.md", "/docs/renderer/vulkan/N7_CLOSED.md")
    for url, page in zip(sources, pages):
        check_url(url, "shared.sources")
        if not urlsplit(url).path.endswith(page):
            raise ValueError(f"shared.sources must link {page} in this position")

    renderers = field(data, "renderers", list, "progress")
    names = [field(renderer, "name", str, "renderer") for renderer in renderers]
    if names != ["R5 DX12", "R5 Vulkan"]:
        raise ValueError("Expected R5 DX12 and R5 Vulkan in that order")
    for renderer in renderers:
        name = renderer["name"]
        for key in ("source", "record", "release"):
            check_url(field(renderer, key, str, name), f"{name}.{key}")
        field(renderer, "works", str, name)
        for key, label, url_key in (("limits", "label", "source"),
                                    ("test_gaps", "label", "source"), ("related", "label", "url")):
            entries = field(renderer, key, list, name)
            if not entries:
                raise ValueError(f"{name}.{key} must contain at least one entry")
            for index, entry in enumerate(entries):
                path = f"{name}.{key}[{index}]"
                field(entry, label, str, path)
                check_url(field(entry, url_key, str, path), path)
                if key != "related":
                    field(entry, "description", str, path)

        phases = field(renderer, "phases", list, name)
        ids = tuple(field(phase, "id", str, name) for phase in phases)
        if ids != PHASE_IDS:
            raise ValueError(f"{name} must list N0 through N8 in order")
        for phase in phases:
            path = f"{name}.{phase['id']}"
            for key in ("name", "description"):
                field(phase, key, str, path)
            if field(phase, "state", str, path) not in {"done", "open"}:
                raise ValueError(f"{path}.state must be done or open")
        done = field(renderer, "done", int, name)
        total = field(renderer, "total", int, name)
        if (total != CHECKS_PER_PHASE * len(phases)
                or done != CHECKS_PER_PHASE * sum(p["state"] == "done" for p in phases)):
            raise ValueError(f"{name} totals do not match phase states")


STYLE = """
:root {
  color-scheme: light dark;
  --bg: #edf3f7; --card: #fff; --text: #152536; --muted: #435668;
  --line: #bac9d4; --link: #075487; --accent: #00644d; --track: #dee9e9;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #0a1018; --card: #101b27; --text: #eff6fc; --muted: #a6b8c9;
    --line: #374959; --link: #86cbff; --accent: #68ebbe; --track: #293d48;
  }
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--text); font: 1rem/1.55 system-ui, sans-serif; }
main { width: min(72rem, 94%); margin: auto; padding: 1.5rem 0 2rem; }
a { color: var(--link); text-underline-offset: .2em; }
a:focus-visible { outline: 2px solid currentColor; outline-offset: 3px; }
nav { display: flex; flex-wrap: wrap; gap: .5rem 1.5rem; }
h1 { font-size: clamp(2rem, 6vw, 3.25rem); letter-spacing: -.04em; line-height: 1.1; }
h2, h3, p { margin: 0 0 .65rem; }
header p { max-width: 70ch; }
.brand-logo { display: block; width: min(100%, 42rem); height: auto; margin: 1.5rem 0; padding: .75rem; background: #dce8f0; border-radius: .75rem; }
.columns { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 1rem; margin-block: 1.5rem; align-items: start; }
.card, .next { background: var(--card); border: 1px solid var(--line); border-radius: 1rem; padding: clamp(1rem, 3vw, 1.5rem); }
.score { font-size: 1.45rem; font-weight: 700; }
progress { display: block; width: 100%; height: .6rem; margin: .25rem 0 1rem; border: 0; border-radius: 1rem; background: var(--track); accent-color: var(--accent); }
progress::-webkit-progress-bar { background: var(--track); border-radius: 1rem; }
progress::-webkit-progress-value { background: var(--accent); border-radius: 1rem; }
progress::-moz-progress-bar { background: var(--accent); border-radius: 1rem; }
.works, .download { margin-bottom: 1rem; }
.phases { list-style: none; padding: 0; margin: 0 0 1.25rem; }
.phases li { border-top: 1px solid var(--line); padding: .5rem 0; }
.phases p { margin: 0; color: var(--muted); }
.phase-title { display: flex; align-items: baseline; justify-content: space-between; gap: .5rem; }
.state { color: var(--muted); font: 700 .88rem ui-monospace, monospace; }
.done { color: var(--accent); }
.limits { padding-inline-start: 1.2rem; }
.limits li { margin-bottom: .65rem; }
summary { cursor: pointer; font-weight: 700; margin-bottom: .65rem; }
summary:focus-visible { outline: 2px solid currentColor; outline-offset: 3px; }
.evidence, footer { color: var(--muted); font-size: .9rem; }
footer { margin-top: 1rem; }
@media (max-width: 48rem) { .columns { grid-template-columns: 1fr; } }
"""


def link(url, label):
    return f'<a href="{escape(url)}">{escape(label)}</a>'


def phase_row(phase):
    state = phase["state"]
    return (
        f'<li><div class="phase-title"><strong>{escape(phase["id"])} '
        f'{escape(phase["name"])}</strong><span class="state {state}">{state.title()}</span></div>'
        f'<p>{escape(phase["description"])}</p></li>'
    )


def limit_row(limit):
    return (f'<li><strong>{escape(limit["label"])}.</strong> {escape(limit["description"])} '
            f'<span class="evidence">{link(limit["source"], "Source")}</span></li>')


def renderer_card(renderer):
    name = escape(renderer["name"])
    done, total = renderer["done"], renderer["total"]
    phases = "\n".join(map(phase_row, renderer["phases"]))
    limits = "\n".join(map(limit_row, renderer["limits"]))
    gaps = "\n".join(map(limit_row, renderer["test_gaps"]))
    related = [link(item["url"], item["label"]) for item in renderer["related"]]
    records = " · ".join([
        link(renderer["source"], "Phase checklist"),
        link(renderer["record"], "Acceptance record"),
        *related,
    ])
    return f"""<article class="card">
<h2>{name}</h2>
<p class="score">{done} of {total} Cordon checks</p>
<progress value="{done}" max="{total}" aria-label="{name} Cordon checks"></progress>
<h3>What the released build does</h3>
<p class="works">{escape(renderer["works"])}</p>
<p class="download">{link(renderer["release"], f"Download {name} for Windows (64-bit)")}</p>
<h3>Phases N0–N8</h3>
<ol class="phases">
{phases}
</ol>
<h3>Known limits</h3>
<ul class="limits">
{limits}
</ul>
<details>
<summary>What the tests did not cover</summary>
<ul class="limits">
{gaps}
</ul>
</details>
<p class="evidence">{records}</p>
</article>"""


def render(data):
    cards = "\n".join(map(renderer_card, data["renderers"]))
    shared = data["shared"]
    sources = " · ".join(link(url, label) for url, label in zip(
        shared["sources"], ("Migration plan", "DX12 acceptance", "Vulkan acceptance"), strict=True))
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>OGSR R5 progress</title>
<link rel="icon" href="assets/ogsr-r5-icon.ico?v=2" sizes="any">
<style>{STYLE}</style>
</head>
<body><main>
<header>
<nav aria-label="Project links">{link(data["repository"], "GitHub repository")}
{link(data["archive"], "Previous progress page")}
{link("n9.html", "DX12 performance work (N9)")}</nav>
<img class="brand-logo" src="assets/ogsr-r5-logo-concept.png" alt="OGSR R5" width="2172" height="724">
<h1>OGSR R5 progress</h1>
<p>{escape(data["intro"])}</p>
<p>{escape(shared["text"])}</p>
<p class="evidence">{sources}</p>
<p>The check results below come from the previous repository. The downloads are built from this one, got a short check and a brief play by the owner, cover Cordon only and require your own game files.</p>
</header>
<div class="columns">
{cards}
</div>
<section class="next">
<h2>What comes next</h2>
<p>{escape(data["next"])}</p>
<p>{link(data["migration"], "Read the migration plan")}</p>
</section>
<footer>{escape(data["byline"])}</footer>
</main></body></html>
"""


def run(description, source, validate, render, valid_message):
    """Command line shared by the page builders."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--check", action="store_true", help="Validate the data without writing HTML")
    parser.add_argument("output", nargs="?", type=Path, help="Path to the generated HTML file")
    args = parser.parse_args()
    if args.check == (args.output is not None):
        parser.error("specify either --check or an output path")
    try:
        data = json.loads(source.read_text(encoding="utf-8"))
        validate(data)
        if args.check:
            print(valid_message)
        else:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(render(data), encoding="utf-8", newline="\n")
    except (OSError, ValueError) as error:
        parser.exit(1, f"Dashboard: {error}\n")


if __name__ == "__main__":
    run(__doc__, DATA, validate, render, "Progress data valid (R5 DX12 and R5 Vulkan).")
