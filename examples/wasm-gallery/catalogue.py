"""The list of plots the gallery page shows, read from the guide: catalogue.py <repository> [out.json]

Each picture of the guide is one plot. Its title is the heading above it, its group is the guide page (on the
gallery page, the section), and its code is what the page includes. Without an output file, only checks that
every DOC_SNIPPET has its place.
"""
import json
import re
import sys
import textwrap
from pathlib import Path

GUIDE = "https://neoqcp.readthedocs.io/en/latest"


def pages(docs):
    """The guide's pages, the gallery first, then in the order of its table of contents."""
    toctree = re.search(r":caption: User guide\n\n(.*?)```", (docs / "index.md").read_text("utf8"), re.S)[1]
    return sorted(toctree.split(), key=lambda page: page != "gallery")


def snippets(docs):
    """{name: (picture, code)} of every DOC_SNIPPET."""
    found = {}
    for path in sorted((docs / "snippets").glob("*.cpp")):
        text = path.read_text("utf8")
        for name in re.findall(r"^DOC_SNIPPET\((\w+)", text, re.M):
            code = re.search(rf"// \[{name}\]\n(.*?)^ *// \[/{name}\]", text, re.S | re.M)[1]
            found[name] = (name.replace("_", "-") + ".png", textwrap.dedent(code).rstrip())
    return found


def plain(markdown):
    """The text of a paragraph, without its marks."""
    text = re.sub(r"\{\w+\}`([^`<]*?)(?: <[^>]*>)?`", r"\1", markdown)
    text = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"<[a-z/][^>]*>", "", text)
    return re.sub(r"[`*]", "", " ".join(text.split()))


def sections(text):
    """(level, heading, body) of each heading of a page; a # in a code block is no heading."""
    parts = re.split(r"^(#{1,4}) ([^\n]+)$|^(```.*?^```)$", text, flags=re.M | re.S)
    found = [[0, "", parts[0]]]
    for marks, heading, block, after in zip(*(parts[i::4] for i in range(1, 5))):
        if marks:
            found.append([len(marks), heading, after])
        else:
            found[-1][2] += block + after
    return found


def slug(heading):
    return re.sub(r"[^a-z0-9]+", "-", plain(heading).lower()).strip("-")


def introduction(body):
    """What a section says before its first example; empty when it starts with one."""
    before = re.split(r"^(?:```|:::)", body, maxsplit=1, flags=re.M)[0]
    paragraphs = (plain(p) for p in re.split(r"\n\s*\n", before) if not re.match(r"\s*(?:[|!(\-]|Reference:)", p))
    return next((p for p in paragraphs if p and not p.endswith(":")), "")


def page_plots(docs, page, known):
    group = ""
    for level, heading, body in sections((docs / f"{page}.md").read_text("utf8")):
        if level == 1 or (level == 2 and page == "gallery"):
            group = plain(heading)
        names = [n for n in re.findall(r":start-after: // \[(\w+)\]", body) if n in known]
        for name in names:
            # Several plots under one heading: the name tells them apart.
            title = plain(heading) if len(names) == 1 else name.split("_", 1)[1].replace("_", " ").capitalize()
            image, code = known[name]
            yield group, {"name": name, "title": title, "text": introduction(body), "image": image, "code": code,
                          "guide": f"{GUIDE}/{page}.html#{slug(heading)}"}


def catalogue(docs):
    known = snippets(docs)
    groups, seen = {}, set()
    for page in pages(docs):
        for group, plot in page_plots(docs, page, known):
            if plot["name"] not in seen:
                seen.add(plot["name"])
                groups.setdefault((page, group), []).append(plot)
    if missing := sorted(set(known) - seen):
        sys.exit(f"in no guide page: {', '.join(missing)}")
    if missing := sorted(image for image, _ in known.values() if not (docs / "images" / image).exists()):
        sys.exit(f"no such picture in docs/images: {', '.join(missing)}")
    return [{"title": title, "showcase": page == "gallery", "plots": plots} for (page, title), plots in groups.items()]


if __name__ == "__main__":
    groups = catalogue(Path(sys.argv[1]) / "docs")
    print(f"{sum(len(group['plots']) for group in groups)} plots in {len(groups)} groups")
    if len(sys.argv) > 2:
        Path(sys.argv[2]).write_text(json.dumps(groups, ensure_ascii=False), "utf8")
