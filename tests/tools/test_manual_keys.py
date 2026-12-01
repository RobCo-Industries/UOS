"""Every named key of the matrix keyboard has a place in the user manual's
section "The keyboard" and in the quick reference. The names come from the
layout table of the library's keyboard guide."""

import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CORE = os.environ.get("ROBCO_CORE", os.path.join(ROOT, "external", "robco-core"))
KBD_DOC = os.path.join(CORE, "docs", "guide", "api", "kbd.md")
MANUAL = os.path.join(ROOT, "docs", "USER_MANUAL.md")
QUICK = os.path.join(ROOT, "docs", "QUICK_REFERENCE.md")


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def named_keys():
    """The legends of two or more letters or digits, but SPACE, in table order."""
    text = read(KBD_DOC)
    part = text.split("## The terminal's layout", 1)[1].split("\n## ", 1)[0]
    names = []
    for line in part.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) < 4 or not cells[0].isdigit():
            continue
        legend = cells[3].strip("`").strip()
        if re.fullmatch(r"[A-Z0-9]{2,}", legend) and legend != "SPACE" and legend not in names:
            names.append(legend)
    return names


def section(text, heading):
    """The text under a heading of any level, up to the next heading of the
    same level or above."""
    m = re.search(r"^(#+) " + re.escape(heading) + r"\n", text, re.M)
    assert m, heading
    rest = text[m.end():]
    end = re.search(r"^#{1," + str(len(m.group(1))) + r"} ", rest, re.M)
    return rest[:end.start()] if end else rest


def test_the_layout_has_fourteen_named_keys():
    names = named_keys()
    assert len(names) == 14, names


def test_the_manual_section_names_every_key():
    part = section(read(MANUAL), "The keyboard")
    table = "\n".join(l for l in part.splitlines() if l.startswith("|"))
    missing = [n for n in named_keys() if "`" + n + "`" not in table]
    assert not missing, missing
    assert "space bar" in part


def test_the_quick_reference_names_every_key():
    text = read(QUICK)
    missing = [n for n in named_keys() if "`" + n + "`" not in text]
    assert not missing, missing
