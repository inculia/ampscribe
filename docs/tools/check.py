"""Compare the AmpScribe manual, sources, DSP circuits and local links."""
from pathlib import Path
import re
from build import DOCS, ROOT, page_targets, pages, resolve

PROJECT = ROOT
SRC = PROJECT / "src"


def equal(got, wanted, label):
    if got != wanted:
        raise ValueError(f"{label}: manual {got!r}, source {wanted!r}")


def tables(filename):
    md = (DOCS / filename).read_text(encoding="utf-8")
    for block in re.findall(r"(?:^\|[^\n]*\|\n)+", md, re.M):
        yield [[col.strip().replace("**", "").replace(chr(96), "")
                for col in row.strip("|").split("|")] for row in block.splitlines()[2:]]


def first(pattern, ctx):
    match = re.search(pattern, ctx)
    if not match:
        raise ValueError("Check the source declaration for " + pattern)
    return match.group(1)


def numbers(raw):
    return [float(x.strip().rstrip("f")) for x in raw.split(",")]


def compare_sources():
    common, more, _troubleshooting = list(tables("03-controls.md"))
    manual = common + more
    [identity] = list(tables("06-integration.md"))[1]
    amps = list(tables("01-playing.md"))[1]
    topology = list(tables("04-dsp.md"))[0]
    params = (SRC / "Params.h").read_text(encoding="utf-8")
    plugin = (SRC / "Plugin.cpp").read_text(encoding="utf-8")
    info = (SRC / "DistrhoPluginInfo.h").read_text(encoding="utf-8")
    prepare = (SRC / "prepare.py").read_text(encoding="utf-8")
    name = first(r'PLUGIN_NAME "(.+?)"', info)
    brand = first(r'PLUGIN_BRAND "(.+?)"', info)
    equal(first(r'getMaker\(\).*?return "(.+?)"', plugin), brand, "VST3 maker")
    for notice in (ROOT / "LICENSE", ROOT / "licenses" / f"{name}.txt"):
        holder = first(r'Copyright \(c\) \d{4} ([^\r\n]+)', notice.read_text(encoding="utf-8"))
        equal(holder, brand, str(notice.relative_to(ROOT)))
    ver = first(r'd_version\(([\d, ]+)\)', plugin).replace(",", ".").replace(" ", "")
    uid = first(r'PLUGIN_UNIQUE_ID (\w+)', info)
    state = first(r'state.key="(.+?)"', plugin)
    dims = [first(r'UI_DEFAULT_'+side+r' (\d+)', info) for side in ["WIDTH", "HEIGHT"]]
    tail = float(first(r'getSampleRate\(\) \* ([.0-9]+)', prepare))
    names, units = [re.findall(r'"([^"]*)"', first(k+r'\[N\]=\{([^}]+)', params))
                    for k in ["names", "units"]]
    equal(identity, [f"{name} {ver}", uid, str(len(names)), state,
                     " × ".join(dims), f"{round(1000*tail)} ms"], name)
    lo, hi, step, defaults = [numbers(first("Patch "+k+r"=\{([^}]+)", params))
                              for k in ["lo", "hi", "step", "defaults"]]
    equal(len(manual), len(names), "control count")
    for i, label in enumerate(names):
        cols = manual[i]
        equal(int(cols[0]), i, label)
        equal(cols[1].replace(" ", "").lower(), label.lower(), label)
        suffix = units[i] if units[i] == "%" else " " + units[i]
        limits = f"{lo[i]:g}〜{hi[i]:g}{suffix}" if units[i] else f"{lo[i]:g} / {hi[i]:g}"
        equal(cols[2].replace("−", "-"), limits, label)
        equal(float(cols[3]), step[i], label)
        equal(float(cols[4].replace("−", "-")), defaults[i], label)
    presets = []
    for title, data in re.findall(r'\{"([^"]+)","[^"]+",\s*(defaults|\{[^}]+\})\}', params):
        presets.append((title, defaults if data == "defaults" else numbers(data[1:-1])))
    circuits = (SRC / "Circuit.h").read_text(encoding="utf-8").split("circuits[NP]={", 1)[1]
    rows = re.findall(r'\{([0-9., \-]+)\}', circuits.split("};", 1)[0])
    guide = (SRC / "Guide.html").read_text(encoding="utf-8")
    for row, (title, patch), dsp, raw in zip(amps, presets, topology, rows, strict=True):
        equal(row[0], title, "preset")
        equal([float(x) for x in row[1:5]], [patch[1], patch[19], patch[6], patch[3]/1000], title)
        equal(dsp[0], title, "circuit")
        model = numbers(raw)
        equal([float(x) for x in dsp[1:7]], [model[i] for i in (0, 1, 4, 5, 11, 13)], title)
        if title not in guide:
            raise ValueError("Missing amp in Guide.html: "+title)
    for file in (ROOT/"README.md", PROJECT/"README.txt", PROJECT/"CHANGELOG.txt", SRC/"Guide.html"):
        if f"{name} {ver}" not in file.read_text(encoding="utf-8"):
            raise ValueError(f"Missing {name} {ver} in {file}")
    print(f"{name} {ver} ({uid})   {len(names)} controls, {len(presets)} presets and circuits OK")


def links():
    items = pages()
    firsts = {p.file.name:p.slug for p in items if p.index == 1}
    anchors = page_targets(items)
    counts = set()
    for md in [ROOT / "README.md", *sorted(DOCS.glob("*.md")), *SRC.glob("*.md"), SRC/"lab/README.md"]:
        for url in re.findall(r'\]\(([^)]+)\)', md.read_text(encoding="utf-8")):
            if url.startswith(("https://", "#")):
                continue
            path = (md.parent / url.split("#")[0]).resolve()
            if not path.exists() or not path.is_relative_to(ROOT):
                raise ValueError(f"{md.name}: {url}")
            if md.parent == DOCS:
                target = resolve(url, anchors)
                if "#" in url and not target.startswith("#"):
                    raise ValueError(f"{md.name}: missing section {url}")
            counts.add(path)
    for url in re.findall(r'src="([^"]+)"', (SRC/"Guide.html").read_text(encoding="utf-8")):
        path = (SRC / url).resolve()
        if not path.is_file() or not path.is_relative_to(DOCS/"assets"):
            raise ValueError("Guide.html: " + url)
        counts.add(path)
    index = (DOCS / "README.md").read_text(encoding="utf-8")
    equal(first(r"A4 全(\d+)ページ", index), str(len(items)+2), "PDF page count")
    for f in firsts:
        numbers = [p.number for p in items if p.file.name == f]
        expected = f"{numbers[0]}〜{numbers[-1]}"
        if not any(f in line and expected in line for line in index.splitlines()):
            raise ValueError(f"{f}: check PDF page range {expected}")
    print(f"{len(counts)} local targets, {len(items)} sections and index OK")


if __name__ == "__main__":
    compare_sources()
    links()
