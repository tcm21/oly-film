"""The Markdown pages against the repository: links, the index, the status table, and paths and commands that exist.

Each fact has one home (AGENTS.md, "Docs"). A page with a line starting `> **Record` near its top tells what was true on its day: only its
links are checked. What a page says in prose is not checked."""

import re
import tomllib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
INDEX = ROOT / "docs" / "notes" / "README.md"
PAGES = sorted(p for top in (ROOT.glob("*.md"), (ROOT / "docs").rglob("*.md"), (ROOT / "cameras").rglob("*.md")) for p in top)
TEXT = {p: p.read_text(encoding="utf-8") for p in PAGES}
RECORDS = {p for p, text in TEXT.items() if any(line.startswith(("> **Record**", "> **Record.**")) for line in text.splitlines()[:6])}
LIVE = [p for p in PAGES if p not in RECORDS and p.name != "NOTICE.md"]  # NOTICE.md names the files of other projects
TOPS = "cameras|card|cardlooks|docs|looklab|looks|lumixfw|olyfw|plugin|sdk|tests"
# files of other projects, that a live page names on purpose
ELSEWHERE = {
    "docs/features/open-gate.md",  # olympus-firmware-notes
    "sdk/arch/epl3/target.toml", "sdk/docs/exif.md", "sdk/docs/hud.md",  # fovea
}


def name(page: Path) -> str:
    return page.relative_to(ROOT).as_posix()


def prose(text: str) -> str:
    """Without the fenced code blocks."""
    return re.sub(r"^```.*?^```", "", text, flags=re.M | re.S)


def links(text: str) -> list[str]:
    return re.findall(r"\]\(([^)\s]+)\)", re.sub(r"`[^`\n]*`", "", prose(text)))


def anchors(text: str) -> set[str]:
    """The ids GitHub gives a page's headings."""
    found: set[str] = set()
    for title in re.findall(r"^#+ +(.*?)\s*$", prose(text), flags=re.M):
        title = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", title).lower()
        slug = base = re.sub(r"[^\w\- ]", "", title).replace(" ", "-")
        n = 0
        while slug in found:
            n += 1
            slug = f"{base}-{n}"
        found.add(slug)
    return found


@pytest.mark.parametrize("page", PAGES, ids=name)
def test_links_lead_somewhere(page):
    broken = []
    for link in links(TEXT[page]):
        if re.match(r"[a-z]+:", link):
            continue
        path, _, anchor = link.partition("#")
        target = (page.parent / path).resolve() if path else page
        if not target.exists() or anchor and target.suffix == ".md" and anchor not in anchors(target.read_text(encoding="utf-8")):
            broken.append(link)
    assert not broken


@pytest.mark.parametrize("page", LIVE, ids=name)
def test_live_pages_name_paths_that_exist(page):
    named = re.findall(rf"`((?:{TOPS})/[\w./-]+)`", prose(TEXT[page]))
    gone = sorted({p for p in named if p not in ELSEWHERE and not (ROOT / p).exists()})
    assert not gone, "fix the path, or add a file of another project to ELSEWHERE"


@pytest.mark.parametrize("page", LIVE, ids=name)
def test_live_pages_name_commands_that_exist(page):
    scripts = tomllib.loads((ROOT / "pyproject.toml").read_text(encoding="utf-8"))["project"]["scripts"]
    used = re.findall(r"uv run (?:--?[\w-]+ (?:usb )?)*([a-z]\w+)", TEXT[page])
    assert set(used) <= {*scripts, "pytest", "python"}


def test_every_page_is_in_an_index():
    linked = {(p.parent / link.partition("#")[0]).resolve() for p in (INDEX, ROOT / "README.md") for link in links(TEXT[p])}
    missing = [name(p) for p in PAGES if p.is_relative_to(ROOT / "docs") and p not in linked]
    assert not missing, "link it from docs/notes/README.md"


def test_the_development_page_lists_every_plugin_and_test_file():
    page = TEXT[ROOT / "docs" / "development.md"]
    wanted = [f"plugin/{p.parent.name}/" for p in ROOT.glob("plugin/*/plugin.toml")] + [p.name for p in ROOT.glob("tests/test_*.py")]
    assert not [w for w in sorted(wanted) if f"`{w}`" not in page]


def status_row(camera: str) -> str:
    row, = [line for line in TEXT[INDEX].splitlines() if line.startswith("| ") and f"[{camera}/05-next-steps.md]" in line]
    return row


@pytest.mark.parametrize("camera", sorted(p.parent.name for p in ROOT.glob("cameras/*/camera.toml")))
def test_the_status_table_names_the_image_on_the_camera(camera):
    known = tomllib.loads((ROOT / "cameras" / camera / "camera.toml").read_text(encoding="utf-8"))["known"]
    row = status_row(camera)
    for part in ("image", "plugin"):
        short = known[part]["sha256"][:8]
        assert short in row
        assert re.search(rf"\b{known[part]['test']}\b", row, re.I)
        assert not [name(p) for p in LIVE if p != INDEX and short in TEXT[p]], "link to the status table instead"


def test_the_status_table_names_the_image_on_the_gf1():
    known = tomllib.loads((ROOT / "lumixfw" / "known.toml").read_text(encoding="utf-8"))["image"]
    row = status_row("gf1")
    assert f"runs image 0x{known['build']:X} " in row
    assert re.search(rf"\b{known['test']}\b", row)
    others = (ROOT / "README.md", ROOT / "docs/notes/gf1/05-next-steps.md")
    assert not [name(p) for p in others if re.search(rf"\b0x{known['build']:X}\b", TEXT[p])], "link to the status table instead"
