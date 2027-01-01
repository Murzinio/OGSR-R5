"""Build the N9 performance tracker page from n9.json. Written by claude-sonnet-5-6."""

from datetime import datetime
from decimal import Decimal
from html import escape
import math
from pathlib import Path

from build import STYLE, check_url, field, link, run


DATA = Path(__file__).with_name("n9.json")
STATES = ("done", "running", "waiting", "blocked", "dropped")
BUILDS = (("r4", "R4"), ("start", "DX12 at start"), ("current", "DX12 now"))
# Key, column heading, True when a higher value is worse.
METRICS = (("fps", "Average fps", False), ("p95", "p95 ms", True), ("low1", "1 % low fps", False))
LOG_SHOWN = 10

N9_STYLE = """
body { overflow-wrap: anywhere; }
.boxes, .tests { display: grid; grid-template-columns: repeat(auto-fit, minmax(min(100%, 20rem), 1fr)); gap: 1rem; margin-block: 1rem; align-items: start; }
.box h2 { font-size: 1.1rem; }
.box p, .tests table { margin: 0; }
.owner { border: 2px solid var(--accent); }
section { margin-top: 2rem; }
table { width: 100%; border-collapse: collapse; font-size: .85rem; font-variant-numeric: tabular-nums; }
caption { text-align: start; font-weight: 700; font-size: 1rem; margin-bottom: .5rem; }
th, td { border-top: 1px solid var(--line); padding: .4rem .2rem; text-align: end; vertical-align: top; overflow-wrap: normal; }
th:first-child { text-align: start; }
caption { overflow-wrap: anywhere; }
.tests .card { padding: 1rem .75rem; }
.verdict { display: block; font-weight: 700; }
.reached { color: var(--accent); }
.step { margin-bottom: .75rem; }
.step summary { margin: 0; }
.step ul { list-style: none; padding: 0; margin: .65rem 0 0; }
.step li, .log li { border-top: 1px solid var(--line); padding: .5rem 0; }
.step li p { margin: 0; color: var(--muted); }
.log { list-style: none; padding: 0; }
.running, .blocked { color: var(--text); }
.step .phase-title > :first-child { min-width: 0; }
.step .phase-title .state { flex-shrink: 0; overflow-wrap: normal; }
"""


def text_field(record, key, path):
    """A string that may be empty."""
    if not isinstance(record, dict) or not isinstance(record.get(key), str):
        raise ValueError(f"{path}.{key} must be a string")
    return record[key]


def date_field(record, key, formats, path):
    value = field(record, key, str, path)
    for pattern in formats:
        try:
            if datetime.strptime(value, pattern).strftime(pattern) == value:
                return value
        except ValueError:
            pass
    raise ValueError(f"{path}.{key} is not a valid date: {value!r}")


def check_cell(row, key, path):
    if key not in row:
        raise ValueError(f"{path}.{key} is required (null until measured)")
    cell = row[key]
    if cell is None:
        return
    names = [metric for metric, _, _ in METRICS]
    if not isinstance(cell, dict) or set(cell) != set(names):
        raise ValueError(f"{path}.{key} must be null or have exactly {', '.join(names)}")
    for name in names:
        value = cell[name]
        if type(value) not in (int, float) or not math.isfinite(value) or value <= 0:
            raise ValueError(f"{path}.{key}.{name} must be a number above 0")


def validate(data):
    for key in ("byline", "title", "now", "goal"):
        field(data, key, str, "n9")
    text_field(data, "owner", "n9")
    date_field(data, "updated", ("%Y-%m-%d %H:%M",), "n9")
    check_url(field(data, "plan", str, "n9"), "n9.plan")

    results = field(data, "results", dict, "n9")
    field(results, "note", str, "results")
    for index, row in enumerate(field(results, "rows", list, "results")):
        path = f"results.rows[{index}]"
        field(row, "test", str, path)
        field(row, "preset", str, path)
        for key, _ in BUILDS:
            check_cell(row, key, path)

    ids = set()
    for index, step in enumerate(field(data, "steps", list, "n9")):
        path = f"steps[{index}]"
        step_id = field(step, "id", str, path)
        if step_id in ids:
            raise ValueError(f"{path}.id {step_id!r} is used twice")
        ids.add(step_id)
        field(step, "name", str, path)
        tasks = field(step, "tasks", list, path)
        if not tasks:
            raise ValueError(f"{path}.tasks must contain at least one task")
        for number, task in enumerate(tasks):
            where = f"{path}.tasks[{number}]"
            field(task, "name", str, where)
            state = field(task, "state", str, where)
            if state not in STATES:
                raise ValueError(f"{where}.state is {state!r}; use one of {', '.join(STATES)}")
            unknown = set(task) - {"name", "state", "note", "link", "who"}
            if unknown:
                raise ValueError(f"{where} has unknown fields: {', '.join(sorted(unknown))}")
            for key in ("note", "link", "who"):
                if key in task:
                    field(task, key, str, where)
            if "link" in task:
                check_url(task["link"], f"{where}.link")
            if state == "dropped" and "note" not in task:
                raise ValueError(f"{where}.note is required for a dropped task")

    for index, entry in enumerate(field(data, "log", list, "n9")):
        path = f"log[{index}]"
        date_field(entry, "date", ("%Y-%m-%d", "%Y-%m-%d %H:%M"), path)
        field(entry, "text", str, path)


def difference(r4, value, higher_is_worse):
    """Percent difference to R4, and whether it is within the 10 % goal."""
    base, now = Decimal(str(r4)), Decimal(str(value))
    # Decimal keeps "exactly 10 % slower" exact; binary floats do not.
    reached = now * 10 <= base * 11 if higher_is_worse else now * 10 >= base * 9
    return float((now - base) * 100 / base), reached


def result_card(row):
    heads = "".join(f'<th scope="col">{label}</th>' for _, label, _ in METRICS)
    lines = []
    for key, label in BUILDS:
        cell = row[key]
        values = "".join(f"<td>{cell[m]:.1f}</td>" if cell else "<td>not measured</td>"
                         for m, _, _ in METRICS)
        lines.append(f'<tr><th scope="row">{label}</th>{values}</tr>')
    values = []
    for metric, _, higher_is_worse in METRICS:
        if not (row["r4"] and row["current"]):
            values.append("<td>not measured</td>")
            continue
        percent, reached = difference(row["r4"][metric], row["current"][metric], higher_is_worse)
        word, style = ("reached", "reached") if reached else ("not reached", "missed")
        # Two decimals near the limit, so a miss never reads as exactly 10 %.
        digits = 2 if 9.9 < abs(percent) < 10.1 else 1
        values.append(f'<td>{percent:+.{digits}f} %<span class="verdict {style}">{word}</span></td>')
    lines.append(f'<tr><th scope="row">Now vs R4</th>{"".join(values)}</tr>')
    return (f'<div class="card"><table><caption>{escape(row["test"])} · {escape(row["preset"])}</caption>'
            f'<thead><tr><th scope="col">Build</th>{heads}</tr></thead>'
            f'<tbody>{"".join(lines)}</tbody></table></div>')


def task_row(task):
    name = link(task["link"], task["name"]) if "link" in task else escape(task["name"])
    extra = "".join(f"<p>{escape(task[key])}</p>" for key in ("who", "note") if key in task)
    state = task["state"]
    return (f'<li><div class="phase-title"><span>{name}</span>'
            f'<span class="state {state}">{state.title()}</span></div>{extra}</li>')


def open_steps(steps):
    """Indexes of the running steps, or of the first unfinished one."""
    running = {i for i, step in enumerate(steps)
               if any(task["state"] == "running" for task in step["tasks"])}
    unfinished = [i for i, step in enumerate(steps)
                  if any(task["state"] not in ("done", "dropped") for task in step["tasks"])]
    return running or set(unfinished[:1])


def step_card(step, is_open):
    tasks = step["tasks"]
    done = sum(task["state"] == "done" for task in tasks)
    return (f'<details class="card step"{" open" if is_open else ""}>'
            f'<summary>{escape(step["id"])}. {escape(step["name"])} '
            f'<span class="state">{done} of {len(tasks)} done</span></summary>'
            f'<ul>{"".join(map(task_row, tasks))}</ul></details>')


def log_list(entries):
    rows = "".join(f'<li><strong>{escape(e["date"])}</strong> {escape(e["text"])}</li>' for e in entries)
    return f'<ul class="log">{rows}</ul>'


def render(data):
    boxes = [f'<div class="card box"><h2>Now</h2><p>{escape(data["now"])}</p></div>']
    if data["owner"].strip():
        boxes.append(f'<div class="card box owner"><h2>Waiting for you</h2><p>{escape(data["owner"])}</p></div>')
    tasks = [task for step in data["steps"] for task in step["tasks"]]
    done = sum(task["state"] == "done" for task in tasks)
    dropped = sum(task["state"] == "dropped" for task in tasks)
    score = f"{done} of {len(tasks)} tasks done" + (f", {dropped} dropped" if dropped else "")
    opened = open_steps(data["steps"])
    steps = "\n".join(step_card(step, i in opened) for i, step in enumerate(data["steps"]))
    # Entries are appended to the file, so of two with one date the later one is newer.
    log = sorted(reversed(data["log"]), key=lambda entry: entry["date"], reverse=True)
    older = log[LOG_SHOWN:]
    more = (f"<details><summary>Older entries ({len(older)})</summary>{log_list(older)}</details>"
            if older else "")
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(data["title"])}</title>
<link rel="icon" href="assets/ogsr-r5-icon.ico?v=2" sizes="any">
<style>{STYLE}{N9_STYLE}</style>
</head>
<body><main>
<header>
<nav aria-label="Project links">{link("index.html", "Progress page")}
{link(data["plan"], "Performance plan")}</nav>
<h1>{escape(data["title"])}</h1>
<p>{escape(data["goal"])}</p>
<p class="evidence">Last updated {escape(data["updated"])}</p>
</header>
<div class="boxes">{"".join(boxes)}</div>
<section>
<h2>Overall progress</h2>
<p class="score">{score}</p>
<progress value="{done}" max="{max(len(tasks), 1)}" aria-label="Tasks done"></progress>
</section>
<section>
<h2>Steps</h2>
{steps}
</section>
<section>
<h2>Results</h2>
<p>{escape(data["results"]["note"])}</p>
<p class="evidence">Reached means within 10 % of R4. Higher is better for fps, lower is better for p95 ms.</p>
<div class="tests">
{chr(10).join(map(result_card, data["results"]["rows"]))}
</div>
</section>
<section>
<h2>Log</h2>
{log_list(log[:LOG_SHOWN])}
{more}
</section>
<footer>{escape(data["byline"])}</footer>
</main></body></html>
"""


if __name__ == "__main__":
    run(__doc__, DATA, validate, render, "N9 data valid.")
