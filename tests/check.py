#!/usr/bin/env python3
"""check.py - what tests/run cannot see with grep

    check.py engine ROOT            without what is between #ifdef PAGER and #endif,
                every file of upstream's is as tests/upstream.sha256 has it
    check.py same A B [pictures]    two logs of a game have the same states of it,
                line for line; with "pictures", the same pictures of a flight as well
    check.py net A B LEAST          two logs of one game over the network: the same
                game at every turn that both have, and LEAST turns of it
    check.py wav FILE               "peak rms limited": the loudest, how loud, and
                how much of it is at the limit, in 1/1000
    check.py tone FILE FROM TO      the note that is heard between those seconds, in Hz
    check.py lit FILE               how many dots of a panel's image are not black
    check.py narrow FILE.ppm        a picture has nothing beside the 320 columns in its middle
    check.py press PIPE BUTTON..    button presses as the Pager sends them; - waits
    check.py zip FILE ROOT          the package has what it should in it, and no more
    check.py docs ROOT              what the READMEs link to is there

It ends with status 0 if all is well, and says on standard error what is not.

Copyright (C) 2026 Luke Macken. GNU General Public License, version 2 or later.
"""
import array
import hashlib
import re
import struct
import sys
import time
import zipfile
from pathlib import Path


def engine(root):
    root = Path(root)
    listed, wrong, blocks = set(), [], 0
    for line in (root / "tests/upstream.sha256").read_text().splitlines():
        digest, name = line.split("  ", 1)
        listed.add(name)
        if not (root / name).is_file():
            wrong.append(f"{name} is missing")
            continue
        out, inside = [], False
        for row in (root / name).read_bytes().splitlines(keepends=True):
            if row == b"#ifdef PAGER\n":
                if inside:
                    wrong.append(f"{name}: one in another")
                inside, blocks = True, blocks + 1
            elif inside:
                if row.startswith(b"#e"):
                    inside = False
                    if row != b"#endif\n":
                        wrong.append(f"{name}: {row.decode().strip()}")
            else:
                out.append(row)
        if hashlib.sha256(b"".join(out)).hexdigest() != digest:
            wrong.append(f"{name} is not upstream's")
    for place in ("engine/src", "engine/maps", "engine/doc"):
        for f in (root / place).rglob("*"):
            if f.is_file() and str(f.relative_to(root)) not in listed:
                wrong.append(f"{f.relative_to(root)} is not upstream's at all")
    said = (root / "engine/UPSTREAM").read_text()
    for name in sorted(listed):
        if b"#ifdef PAGER\n" in (root / name).read_bytes() and name.removeprefix("engine/") not in said:
            wrong.append(f"{name} is not in UPSTREAM")
    if not blocks:
        wrong.append("nothing is there for the Pager")
    if wrong:
        sys.exit("; ".join(wrong))


STATE = re.compile(r"^(\S+ )?(\d+) ([0-9a-f]{8}) ((?:flight|menu|text) .*)$")


def states(path, pictures):
    out = []
    for line in Path(path).read_text(errors="replace").splitlines():
        m = STATE.match(line)
        if m:
            # (a menu is not the same picture: the port names its buttons there)
            out.append((m.group(1), m.group(2), m.group(3) if pictures and m.group(4).startswith("flight") else "", m.group(4)))
        elif not line.startswith("exit "):
            out.append(line)
    return out


def same(a, b, pictures=""):
    x, y = states(a, pictures), states(b, pictures)
    if len(x) < 10:
        sys.exit(f"only {len(x)} lines")
    for i, (p, q) in enumerate(zip(x, y)):
        if p != q:
            sys.exit(f"line {i + 1}: {p} and {q}")
    if len(x) != len(y):
        sys.exit(f"{len(x)} lines and {len(y)}")


def net(a, b, least):
    """two programs' lines of one game over the network: the same game at every turn that both
    are in. (Upstream's game takes no more keys from the other player once its own player has
    won or lost: from there on the two are not the same game, and need not be.)"""
    def turns(path):
        seen = {}
        for line in Path(path).read_text(errors="replace").splitlines():
            m = re.search(r" (?:flight|over) play=3 .* move=(\d+) .* end=(\d+) .* game=([0-9a-f]+)", line)
            if m and m.group(2) == "0":
                seen.setdefault(int(m.group(1)), m.group(3))
        return seen
    x, y = turns(a), turns(b)
    both = sorted(set(x) & set(y))
    differ = [t for t in both if x[t] != y[t]]
    if differ:
        sys.exit(f"they differ from turn {differ[0]} on")
    if len(both) < int(least):
        sys.exit(f"only {len(both)} turns")


def samples(path):
    s = array.array("h", Path(path).read_bytes()[44:])
    if sys.byteorder == "big":
        s.byteswap()
    return s


def wav(path):
    s = samples(path)
    if not s:
        sys.exit("no sound in it")
    peak = max(max(s), -min(s))
    print(peak, int((sum(v * v for v in s) / len(s)) ** .5), 1000 * sum(abs(v) >= 32767 for v in s) // len(s))


def tone(path, start, end, rate=16000):
    """the period that the wave repeats with best: what the speaker was told to play"""
    s = samples(path)[int(float(start) * rate):int(float(end) * rate)]
    if len(s) < 800 or not any(s):
        sys.exit("no sound there")
    best, at = 0, 0
    for lag in range(rate // 2500, rate // 60):
        v = sum(a * b for a, b in zip(s, s[lag:]))
        if v > best * 1.02:             # (the shortest one: its doubles are as good)
            best, at = v, lag
    print(round(rate / at) if at else 0)


def lit(path, where=""):
    """how many dots of the panel are not black; "sides": of those beside the 320 in the middle"""
    data = Path(path).read_bytes()
    if where == "sides":
        side = 80 * 222 * 2             # (a row of the panel is a column as it is looked at)
        data = data[:side] + data[-side:]
    print(sum(1 for i in range(0, len(data), 2) if data[i] or data[i + 1]))


def narrow(path):
    """a picture of the panel, as it is looked at: nothing left and right of the 320 in the middle"""
    head, data = Path(path).read_bytes().split(b"\n255\n", 1)
    w, h = map(int, head.split()[1:3])
    side = (w - 320) // 2
    inside = outside = 0
    for y in range(h):
        row = data[y * w * 3:(y + 1) * w * 3]
        outside += sum(1 for x in list(range(side)) + list(range(w - side, w)) if any(row[x * 3:x * 3 + 3]))
        inside += sum(1 for x in range(side, w - side) if any(row[x * 3:x * 3 + 3]))
    if outside or inside < 500:
        sys.exit(f"{outside} dots beside it, {inside} in it")


def press(path, *buttons):
    codes = {"up": 103, "down": 108, "left": 105, "right": 106, "red": 304, "green": 305, "power": 116}
    with open(path, "wb", buffering=0) as f:
        def event(kind, code, value):
            f.write(struct.pack("<IIHHi", 0, 0, kind, code, value))
        for b in buttons:
            if b == "lost":             # (what the kernel says when it had too many to keep)
                event(0, 3, 0)
            elif b[0] == "+":           # (and it stays pressed)
                event(1, codes[b[1:]], 1)
                event(0, 0, 0)
                continue
            elif b != "-":
                name, _, held = b.partition(":")
                event(1, codes[name], 1)
                event(0, 0, 0)
                time.sleep(float(held or .1))
                event(1, codes[name], 0)
                event(0, 0, 0)
            time.sleep(.6)


def package(path, root):
    root = Path(root)
    want = {"sopwith/" + n for n in ("sopwith", "payload.sh", "COPYING.md", "NOTICE.txt", "MUSL.TXT")}
    want |= {"sopwith/maps/" + f.name for f in (root / "engine/maps").glob("*.sop")}
    with zipfile.ZipFile(path) as z:
        have = set(z.namelist())
        notice = z.read("sopwith/NOTICE.txt").decode() if "sopwith/NOTICE.txt" in have else ""
        program = z.read("sopwith/sopwith")[:20] if "sopwith/sopwith" in have else b""
    wrong = [f"{n} is missing" for n in sorted(want - have)] + [f"{n} is too much" for n in sorted(have - want)]
    if not re.search(r"^Built from commit \S", notice, re.M):
        wrong.append("the notice does not say what it was built from")
    # an ELF for a 32-bit little-endian MIPS
    if program[:6] != b"\x7fELF\x01\x01" or program[18:20] != b"\x08\x00":
        wrong.append("the program is not one for the Pager")
    if wrong:
        sys.exit("; ".join(wrong))


def docs(root):
    root, wrong = Path(root), []
    for name in ("README.md", "tests/README.md"):
        text = (root / name).read_text()
        for link in re.findall(r"\]\(([^)\s]+)\)|(?:src|href)=\"([^\"]+)\"", text):
            link = link[0] or link[1]
            if link.startswith(("http:", "https:")):
                continue
            path, _, anchor = link.partition("#")
            if path and not (root / name).parent.joinpath(path).exists():
                wrong.append(f"{name}: {path}")
            if anchor and not path:
                heads = [re.sub(r"[^\w\- ]", "", h.strip().lower()).replace(" ", "-") for h in re.findall(r"^#+ (.*)", text, re.M)]
                if anchor not in heads:
                    wrong.append(f"{name}: #{anchor}")
    if wrong:
        sys.exit(", ".join(wrong))


if __name__ == "__main__":
    {f.__name__: f for f in (engine, same, net, wav, tone, lit, narrow, press, package, docs)}[sys.argv[1]](*sys.argv[2:])
