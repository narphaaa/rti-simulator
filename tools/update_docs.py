#!/usr/bin/env python3
"""Copy measured results into the docs, so the numbers can't drift.

    rti-simulator study --csv docs/results.csv --map docs/error-map.csv
    rti-simulator walk --csv docs/real-walks.csv
    python3 tools/update_docs.py            # rewrite the tables and the map
    python3 tools/update_docs.py --check    # fail if anything is out of date

Tables go between <!-- results:NAME --> markers in the markdown files.
Needs nothing except Python 3.9 or newer.
"""

import csv
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MISSED = 2.8  # errors this big mean nobody was detected

LAYOUTS = {"cube8": "8 in the corners", "ring16": "16 in two rings", "ring24": "24 in three rings"}


WALKERS = {
    "guess-the-middle": "guess the middle of the house",
    "published-example": "the example program published with the data",
    "image-only": "this solver, one image at a time",
    "tracked": "this solver, with the tracker",
}


def read(name):
    with open(ROOT / "docs" / name, newline="") as f:
        return list(csv.DictReader(f))


def metres(value):
    value = float(value)
    return "not detected" if value > MISSED else f"{value:.3f}m"


def percent(value):
    return f"{float(value):.0f}%"


def markdown(header, rows):
    lines = ["| " + " | ".join(header) + " |", "|" + " --- |" * len(header)]
    return "\n".join(lines + ["| " + " | ".join(row) + " |" for row in rows])


def tables(results):
    of = lambda study: [r for r in results if r["study"] == study]
    find = lambda layout, method: next(
        r for r in of("layout") if (r["layout"], r["method"]) == (layout, method))

    accuracy = lambda r: [percent(r["found_pct"]), metres(r["median_error_m"]), metres(r["p90_error_m"])]
    guess = find("none", "guess-the-middle")

    summary = [["guess the middle of the room"] + accuracy(guess)]
    for layout, method in (("cube8", "tikhonov"), ("ring24", "tikhonov"), ("cube8", "smooth"), ("ring24", "smooth")):
        row = find(layout, method)
        summary.append([f"{LAYOUTS[layout]}, {method}"] + accuracy(row) + [row["extra_targets"]])
    summary[0].append("–")
    summary_header = ["sensors and method", "found", "median error", "90th percentile", "false targets"]

    return {
        "summary": markdown(summary_header, summary),
        "layout": markdown(
            ["sensors", "method", "found", "median error", "90th percentile", "false targets"],
            [["none", "guess the middle"] + accuracy(guess) + ["–"]]
            + [[LAYOUTS[r["layout"]], r["method"]] + accuracy(r) + [r["extra_targets"]]
               for r in of("layout") if r is not guess]),
        "noise": markdown(
            ["noise", "found", "median error", "90th percentile", "false targets"],
            [[f"{r['noise_db']}dB"] + accuracy(r) + [r["extra_targets"]] for r in of("noise")]),
        "empty": markdown(
            ["noise", "false targets per scan"],
            [[f"{r['noise_db']}dB", r["extra_targets"]] for r in of("empty")]),
        "people": markdown(
            ["people", "all found", "median error", "90th percentile", "false targets"],
            [[r["people"]] + accuracy(r) + [r["extra_targets"]] for r in of("people")]),
        "resolution": markdown(
            ["voxel size", "voxels", "found", "median error", "90th percentile"],
            [[f"{r['voxel_m']}m", f"{round(2 / float(r['voxel_m'])) ** 3:,}"] + accuracy(r)
             for r in of("resolution")]),
    }


def walk_table(results):
    rows = lambda walk: {r["method"]: r for r in results if r["walk"] == walk}
    tuned, fresh = rows("1"), rows("2")
    return markdown(
        ["method", "median error", "90th percentile", "within 1m", "median on walk 1, used for tuning"],
        [[name, fresh[m]["median_error_m"] + "m", fresh[m]["p90_error_m"] + "m",
          percent(fresh[m]["within_1m_pct"]), tuned[m]["median_error_m"] + "m"] for m, name in WALKERS.items()])


# ---- the error map ----

# pale to dark in one blue, so bigger errors always look darker
STOPS = [(243, 241, 234), (158, 193, 250), (68, 136, 255), (30, 74, 168), (12, 28, 74)]
WORST = 1.0  # metres. anything worse gets the darkest colour.


def colour(value):
    position = min(1.0, max(0.0, value)) * (len(STOPS) - 1)
    low = min(int(position), len(STOPS) - 2)
    t = position - low
    return "#" + "".join(f"{round(a * (1 - t) + b * t):02x}" for a, b in zip(STOPS[low], STOPS[low + 1]))


def error_map(points):
    size, top, gap = 336, 56, 64  # one room in pixels, space above it, space between rooms
    scale = size / 2.0            # pixels per metre
    width, height = 880, 436
    out = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" width="{width}" height="{height}" '
        'font-family="Instrument Sans, Segoe UI, Helvetica, Arial, sans-serif" font-size="14" fill="#111010">',
        "<title>location error across the floor, for two sensor layouts</title>",
        f'<rect width="{width}" height="{height}" fill="#F3F1EA"/>',
    ]
    rings = [(x, y) for x in (0, 1, 2) for y in (0, 1, 2) if (x, y) != (1, 1)]
    corners = [(x, y) for x in (0, 2) for y in (0, 2)]
    for panel, (layout, title, sensors) in enumerate(
            [("cube8", "8 sensors, one in each corner", corners), ("ring24", "24 sensors, in three rings", rings)]):
        left = 16 + panel * (size + gap)
        rows = [p for p in points if p["layout"] == layout]
        values = sorted(float(p["median_error_m"]) for p in rows)
        median = values[len(values) // 2]
        typical = "usually missed entirely" if median > MISSED else f"typically {median * 100:.0f}cm off"
        out.append(f'<text x="{left}" y="24" font-weight="600">{title}</text>')
        out.append(f'<text x="{left}" y="43" fill="#5f5b55">{typical}</text>')
        out.append('<g shape-rendering="crispEdges">')
        cell = 1.5 / 15
        for p in rows:
            x, y, error = float(p["x_m"]), float(p["y_m"]), float(p["median_error_m"])
            out.append(
                f'<rect x="{left + (x - cell / 2) * scale:.1f}" y="{top + (2 - y - cell / 2) * scale:.1f}" '
                f'width="{cell * scale:.1f}" height="{cell * scale:.1f}" fill="{colour(error / WORST)}"/>')
        out.append("</g>")
        out.append(f'<rect x="{left}" y="{top}" width="{size}" height="{size}" fill="none" stroke="#111010" stroke-opacity="0.5"/>')
        for x, y in sensors:
            out.append(f'<circle cx="{left + x * scale:.0f}" cy="{top + (2 - y) * scale:.0f}" r="6" '
                       'fill="#111010" stroke="#F3F1EA" stroke-width="2"/>')
    # colour scale
    left, bar = width - 48, 160
    for i in range(bar):
        out.append(f'<rect x="{left}" y="{top + i}" width="12" height="1.5" fill="{colour(1 - i / (bar - 1))}"/>')
    out.append(f'<rect x="{left}" y="{top}" width="12" height="{bar}" fill="none" stroke="#111010" stroke-opacity="0.3"/>')
    for label, y in (("1m+", top + 6), ("50cm", top + bar / 2 + 5), ("0", top + bar + 4)):
        out.append(f'<text x="{left - 6}" y="{y:.0f}" text-anchor="end" font-size="12" fill="#5f5b55">{label}</text>')
    out.append(f'<text x="16" y="{top + size + 30}" fill="#5f5b55">each square is a person standing at that spot, 25 noisy scans each</text>')
    return "\n".join(out + ["</svg>", ""])


def main():
    check = "--check" in sys.argv[1:]
    wanted = {}
    generated = tables(read("results.csv")) | {"walks": walk_table(read("real-walks.csv"))}
    used = set()
    for path in [ROOT / "README.md", *sorted((ROOT / "docs").glob("*.md"))]:
        text = path.read_text(encoding="utf-8")
        for name, table in generated.items():
            start, end = f"<!-- results:{name} -->", f"<!-- /results:{name} -->"
            if start in text:
                used.add(name)
                before, rest = text.split(start, 1)
                text = before + start + "\n" + table + "\n" + end + rest.split(end, 1)[1]
        wanted[path] = text
    picture = error_map(read("error-map.csv"))
    wanted[ROOT / "docs" / "error-map.svg"] = picture

    if missing := set(generated) - used:
        sys.exit(f"no markers found for: {', '.join(sorted(missing))}")
    stale = [p for p, text in wanted.items() if not p.exists() or p.read_text(encoding="utf-8") != text]
    for path in stale:
        if not check:
            path.write_text(wanted[path], encoding="utf-8")
        print(("out of date: " if check else "updated ") + str(path.relative_to(ROOT)))
    if check and stale:
        sys.exit("run: python3 tools/update_docs.py")


if __name__ == "__main__":
    main()
