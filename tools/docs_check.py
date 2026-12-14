#!/usr/bin/env python3
"""The documents against the code: what they name must exist.

    python tools/docs_check.py

Checked in AGENTS.md, README.md, modloader/README.md and docs/:
  - links to files, and links to headings inside the repository's documents;
  - paths in backticks (`src/...`, `tools/...`, `third_party/...`) and tools by name (`x.py`);
  - sections named in the documents and in the code's comments: NAME.md "Section";
  - switches (VCS_*, PS2X_*): those the documents name are in the code; those the code reads from the environment are in
    docs/SWITCHES.md;
  - F2 paths in FORK.md, CONTROLS.md and README.md (*Page > Section > Setting*): page, section and label exist.
DECISIONS.md, FORK_IMPORTS.md and PS2RECOMP_PATCHES.md are logs: what they say was there may be gone, so their files and
switches are only checked as links. Exit code 1 when something is missing.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import toolchain as tc  # noqa: E402

CODE = ("src", "launcher", "tools", "game", "third_party/PS2Recomp", "CMakeLists.txt", ".github")
CODE_TYPES = (".cpp", ".h", ".hpp", ".c", ".mm", ".py", ".txt", ".toml", ".yml", ".hlsl", ".cmake", ".in", ".inl")
TOOL_DIRS = ("tools", "launcher", "third_party/PS2Recomp/tools")
LOGS = {"docs/DECISIONS.md", "docs/FORK_IMPORTS.md", "docs/PS2RECOMP_PATCHES.md"}
OTHERS = {  # named in the documents, not this repository's
    "vu1dis.py", "quickcheck.py", "setup.py"}
SWITCH = r"\b((?:VCS|PS2X)_[A-Z0-9_]+)\b"


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


def code_files():
    for base in CODE:
        if os.path.isfile(base):
            yield base
            continue
        for folder, dirs, files in os.walk(base):
            dirs[:] = [d for d in dirs if d not in ("build", "__pycache__", "generated")]
            for f in files:
                if f.endswith(CODE_TYPES):
                    yield os.path.join(folder, f).replace("\\", "/")


def plain(text):
    return re.sub(r"[`*]", "", re.sub(r"\s+", " ", text)).strip().lower()


def anchor(heading):
    return re.sub(r"[^\w\- ]", "", heading.strip().lower()).replace(" ", "-")


def main():
    os.chdir(tc.ROOT)
    problems = []
    code = {p: read(p) for p in code_files() if p != "tools/docs_check.py"}
    text = "\n".join(code.values())
    docs = {os.path.join(d, f).replace("\\", "/"): None for d, _, fs in os.walk("docs") for f in fs if f.endswith(".md")}
    docs.update({p: None for p in ("AGENTS.md", "README.md", "modloader/README.md") if os.path.exists(p)})
    docs = {p: read(p) for p in docs}
    by_name = {os.path.basename(p): p for p in docs if p.startswith("docs/")}

    in_code = set(re.findall(SWITCH, text))
    read_env = set(re.findall(r'(?:getenv|env\w*)\(\s*"((?:VCS|PS2X)_[A-Z0-9_]+)"', text))
    read_env |= set(re.findall(r'\.env = "((?:VCS|PS2X)_[A-Z0-9_]+)"', text))
    table = read("docs/SWITCHES.md")
    for name in sorted(read_env - set(re.findall(SWITCH, table))):
        problems.append("docs/SWITCHES.md: %s is read by the code, not listed" % name)

    names = {plain(m) for m in re.findall(r'(?:label|section|page) = "([^"]+)"', text)}
    names |= {plain(m) for m in re.findall(r'"([A-Z][^"\\\n]{2,60})"', "\n".join(v for k, v in code.items() if k.startswith("src/")))}
    short = {re.sub(r" \(.*", "", n) for n in names}

    for path, s in sorted(docs.items()):
        folder = os.path.dirname(path)
        for target, frag in re.findall(r"\]\((?!https?:)([^)#\s]*)(?:#([^)]*))?\)", s):
            full = os.path.normpath(os.path.join(folder, target)).replace("\\", "/") if target else path
            if not os.path.exists(full):
                problems.append("%s: link to %s, which is not there" % (path, target))
            elif frag and full in docs and frag not in {anchor(h) for h in re.findall(r"(?m)^#+ (.+)$", docs[full])}:
                problems.append("%s: link to %s#%s, no such heading" % (path, target, frag))
        if path in LOGS:
            continue
        for name in sorted(set(re.findall(SWITCH, s))):
            if name not in in_code and not any(c.startswith(name) for c in in_code):
                problems.append("%s: switch %s is not in the code" % (path, name))
        for name in sorted(set(re.findall(r"\b([a-z][a-z0-9_]+\.py)\b", s)) - OTHERS):
            if not any(os.path.exists(os.path.join(d, name)) for d in TOOL_DIRS):
                problems.append("%s: no tool %s" % (path, name))
        for name in sorted(set(re.findall(r"`((?:src|tools|launcher|game|assets|third_party)/[\w./+-]+)`", s))):
            if not os.path.exists(name) and not os.path.exists(name + ".cpp"):
                problems.append("%s: no file %s" % (path, name))
        if os.path.basename(path) in ("FORK.md", "CONTROLS.md", "README.md"):
            for trail in re.findall(r"\*([A-Z][^*\n]*? > [^*\n]+)\*", s):
                for part in trail.split(" > "):
                    part = plain(part)
                    if part not in names and part not in short:
                        problems.append("%s: no page, section or setting \"%s\" (%s)" % (path, part, trail))

    heads = lambda name: set(re.findall(r"(?m)^#+ (\d+[a-z]*)\b", docs["docs/" + name]))  # noqa: E731
    numbers, speed_numbers = heads("game-internals.md"), heads("PERFORMANCE.md")
    for path, s in sorted({**docs, **code}.items()):
        if path.startswith("third_party/") and "gta-recomp" not in s:
            continue
        s = re.sub(r"\n\s*(?://|#|\*)?\s*", " ", s)
        for name, section in re.findall(r'\b([\w-]+\.md)(?: \d+[a-z]*)? "([^"\n]{3,90})"', s):
            if name in by_name and plain(section).rstrip(".") not in plain(docs[by_name[name]]):
                problems.append("%s: %s has no \"%s\"" % (path, name, section))
        for number in set(re.findall(r"\bgame-internals(?:\.md|\]\([^)]*\))? (\d+[a-z]*)\b", s)):
            if number not in numbers:
                problems.append("%s: game-internals.md has no section %s" % (path, number))
        for number in set(re.findall(r"\bPERFORMANCE\.md(?: section)? (\d+)\b", s)):
            if number not in speed_numbers:
                problems.append("%s: PERFORMANCE.md has no section %s" % (path, number))

    for p in problems:
        print(p)
    print("docs_check: %d documents, %d switches, %d problems" % (len(docs), len(read_env), len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
