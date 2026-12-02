#!/usr/bin/env python3
"""Build, list and check UOS tape folders. See docs/modules/holo.md.

    mkholo.py build --title TEXT --out FOLDER [--rimg PATH] SOURCE
    mkholo.py list [--rimg PATH] FOLDER
    mkholo.py check [--rimg PATH] FOLDER...

A tape is a folder right inside /UOS/HOLO. It holds one text item of kind 4
per text, NAME.HTP, and a label TAPE.HTP of kind 5 with the tape's title
and the order of the items. The format is in RobCo-Core's
docs/spec/IMAGE_FORMAT.md: "Data items", "Text payload", "The label of a
tape" and "Stored tapes of a terminal".

build takes the .TXT files of SOURCE in name order. With ORDER.TXT, each
non-blank line not starting with '#' is "FILE.TXT Entry title" and gives
the order; every .TXT file must be listed. Without it, the first line of
each file is the entry title and the rest is the text. START.TXT gives the
item START.HTP, with the entry title as its META title. The label takes
--title as its title and names the items in order. Every file comes from
`rimg.py data`, so the output holds no time, path or user name.

FOLDER must be a tape folder name: 1 to 8 of A-Z, 0-9, _ and -, starting
with a letter or a digit. If it exists, it may hold only files that the
build writes again: an older build of the same tape. Anything else stops the build, and nothing is written.

list prints the tape's title and its items in the order a terminal shows.
It fails on a folder that check refuses.
check validates a tape folder: every .HTP file is a valid item of kind 4,
or TAPE.HTP of kind 5, the label parses, and every name in it exists.
A tape needs no label: without one its title is the folder's name and its
items come in name order, as on a terminal. A folder with no item is a
valid tape that holds no text.
Every file name and every name in the label is NAME.HTP with NAME 1 to 8
of A-Z, 0-9, _ and -: a name a terminal lists.

The rimg layer comes from RobCo-Core's tools/rimg.py. Every command uses
--rimg if given, else $ROBCO_CORE/tools/rimg.py if ROBCO_CORE is set and
not empty, else external/robco-core/tools/rimg.py beside this tools/
folder. A path given by --rimg or ROBCO_CORE that does not exist is an
error, with no fallback.

Exit codes: 0 ok, 1 bad input or invalid tape, 2 a file cannot be read or
written, 3 rimg.py not found, 64 usage.
"""

import argparse
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile

EX_OK, EX_BAD, EX_IO, EX_RIMG, EX_USAGE = 0, 1, 2, 3, 64

KIND_TEXT = 4
KIND_LABEL = 5
TITLE_FIELD = 64
TITLE_MAX = 63
ITEMS_MAX = 32          # items a terminal lists
ORDER_MAX = 31          # keys 1 to 31 of [items]
FILE_MAX = 65536        # HI_FILE_MAX in src/holo/holoitem.h
FILE_MIN = 0x60         # HI_FILE_MIN: the bytes rimg_validate reads
LABEL = "TAPE.HTP"
# A terminal lists an item whose NAME is 1 to 8 of these. A folder name too.
NAME_CHARS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
FOLDER_CHARS = NAME_CHARS


class BadInput(Exception):
    pass


class TapeError(Exception):
    """name is the error name of hi_err_t, as tests/host/holocheck.c prints it."""

    def __init__(self, name, msg):
        super().__init__(msg)
        self.name = name


RIMG_NOT_FOUND = "rimg.py not found: give --rimg, set ROBCO_CORE, or run from a UOS checkout"


class RimgMissing(Exception):
    pass


def rimg_path(path=None):
    """The rimg.py to load. A path the user gave is never replaced by another."""
    if path is not None:
        if not os.path.isfile(path):
            raise RimgMissing(f"--rimg {path}: no such file")
        return path
    # An empty ROBCO_CORE counts as not set.
    core = os.environ.get("ROBCO_CORE")
    if core:
        found = os.path.join(core, "tools", "rimg.py")
        if not os.path.isfile(found):
            raise RimgMissing(f"ROBCO_CORE is set and {found} does not exist")
        return found
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    found = os.path.join(here, "external", "robco-core", "tools", "rimg.py")
    if not os.path.isfile(found):
        raise RimgMissing(RIMG_NOT_FOUND)
    return found


def load_rimg(path=None):
    path = rimg_path(path)
    spec = importlib.util.spec_from_file_location("rimg", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    mod.PATH = path
    return mod


def printable(raw):
    return all(0x20 <= c <= 0x7E for c in raw)


def text_ok(raw):
    return all(0x20 <= c <= 0x7E or c in (9, 10, 13) for c in raw)


def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


def check_title(where, title):
    """A META title: 1 to 63 printable ASCII characters, so a NUL always ends it."""
    raw = title.encode("ascii", "replace")
    if not title or not printable(raw) or any(ord(ch) > 0x7E for ch in title):
        raise BadInput(f"{where}: entry title is empty or not printable ASCII")
    if len(raw) > TITLE_MAX:
        raise BadInput(f"{where}: entry title is {len(raw)} characters, more than {TITLE_MAX}")
    return title


def tape_title(title):
    try:
        raw = title.encode("ascii")
    except UnicodeEncodeError:
        raise BadInput("tape title is not ASCII")
    if not raw or not printable(raw):
        raise BadInput("tape title is empty or not printable ASCII")
    if len(raw) > TITLE_MAX:
        raise BadInput(f"tape title is {len(raw)} characters, more than {TITLE_MAX}")
    return title


def item_name(src):
    """START.TXT gives START.HTP. Refuses TAPE and any stem a terminal does not list."""
    stem = src[:-4].upper()
    if stem == "TAPE":
        raise BadInput(f"{src}: the name TAPE is the label's")
    if not 1 <= len(stem) <= 8 or not set(stem) <= NAME_CHARS:
        raise BadInput(f"{src}: no valid item name: 1 to 8 of A-Z, 0-9, _ and -,"
                       " then .TXT")
    return stem + ".HTP"


def item_file_ok(name):
    """NAME.HTP, any case, with NAME 1 to 8 of NAME_CHARS: a name a terminal lists."""
    up = name.upper()
    return up.endswith(".HTP") and 1 <= len(up) - 4 <= 8 and set(up[:-4]) <= NAME_CHARS


def folder_name_ok(name):
    up = name.upper()
    # The first is a letter or a digit: the directory parser refuses `-`.
    return 1 <= len(up) <= 8 and set(up) <= FOLDER_CHARS and up[0] not in "_-"


def collect(folder):
    """Returns [(item name, title, text bytes)] from a source folder, in order."""
    names = sorted(n for n in os.listdir(folder)
                   if n.upper().endswith(".TXT") and n.upper() != "ORDER.TXT"
                   and os.path.isfile(os.path.join(folder, n)))
    order = next((n for n in os.listdir(folder) if n.upper() == "ORDER.TXT"), None)
    pairs = []
    if order is not None:
        raw = read_bytes(os.path.join(folder, order))
        if not text_ok(raw):
            raise BadInput(f"{order}: not plain ASCII")
        listed = []
        for num, line in enumerate(raw.decode("ascii").splitlines(), 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split(None, 1)
            if len(parts) != 2:
                raise BadInput(f"{order} line {num}: expected FILE.TXT and an entry title")
            fname, title = parts
            match = next((n for n in names if n.upper() == fname.upper()), None)
            if match is None:
                raise BadInput(f"{order} line {num}: {fname} is not a .TXT file in the folder")
            if match in listed:
                raise BadInput(f"{order} line {num}: {fname} is listed twice")
            listed.append(match)
            pairs.append((match, check_title(f"{order} line {num}", title),
                          read_bytes(os.path.join(folder, match))))
        missing = [n for n in names if n not in listed]
        if missing:
            raise BadInput(f"{order}: {missing[0]} is not listed")
    else:
        for n in names:
            data = read_bytes(os.path.join(folder, n))
            nl = data.find(b"\n")
            first, body = (data, b"") if nl < 0 else (data[:nl], data[nl + 1:])
            first = first.rstrip(b"\r").strip()
            if not printable(first):
                raise BadInput(f"{n}: entry title is empty or not printable ASCII")
            pairs.append((n, check_title(n, first.decode("ascii")), body))
    if not pairs:
        raise BadInput(f"{folder}: no .TXT files")
    if len(pairs) > ITEMS_MAX:
        raise BadInput(f"{folder}: {len(pairs)} texts, more than {ITEMS_MAX}")
    entries, seen = [], set()
    for src, title, body in pairs:
        name = item_name(src)
        if name in seen:
            raise BadInput(f"{src}: a second source for {name}")
        seen.add(name)
        entries.append((name, title, body))
    return entries


def label_payload(names):
    """The label's INI text. Keys end at 31: with 32 items the 32nd goes unnamed.

    A terminal lists the items the label does not name after the named ones,
    by the byte order of their upper case names. With one item left, that
    order is the item alone, so it still comes last, as in the source order.
    """
    lines = ["version = 1", "", "[items]"]
    for i, name in enumerate(names[:ORDER_MAX], 1):
        # A value that starts with '#' would read as a comment.
        lines.append(f'{i} = "{name}"' if name.startswith("#") else f"{i} = {name}")
    return ("\n".join(lines) + "\n").encode("ascii")


def rimg_data(rimg, tmp, payload, kind, name, title, out):
    """Runs `rimg.py data`. Its refusal becomes BadInput with its message."""
    src = os.path.join(tmp, "payload")
    with open(src, "wb") as f:
        f.write(payload)
    r = subprocess.run([sys.executable, rimg.PATH, "data", src, "-o", out, f"--kind={kind}",
                        f"--name={name}", f"--title={title}"], capture_output=True, text=True)
    if r.returncode != 0:
        msg = r.stderr.strip().splitlines()[-1] if r.stderr.strip() else f"exit {r.returncode}"
        raise BadInput(msg)


def write_new(path, data):
    """Removes the old file and creates a new one. O_EXCL never follows a link put there."""
    try:
        os.unlink(path)
    except FileNotFoundError:
        pass
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o644)
    with os.fdopen(fd, "wb") as f:
        f.write(data)


def build_tape(rimg, title, source, out):
    """Writes the tape folder `out`. Writes nothing when any check fails."""
    tape_title(title)
    base = os.path.basename(os.path.normpath(out))
    if not folder_name_ok(base):
        raise BadInput(f"{base}: no tape folder name: 1 to 8 of A-Z, 0-9, _ and -,"
                       " starting with a letter or a digit")
    if os.path.islink(os.path.normpath(out)):
        raise BadInput(f"{out}: a symbolic link, not a folder")
    if os.path.exists(out) and not os.path.isdir(out):
        raise BadInput(f"{out}: not a folder")
    entries = collect(source)
    names = [n for n, _, _ in entries] + [LABEL]
    if os.path.isdir(out):
        for n in sorted(os.listdir(out)):
            path = os.path.join(out, n)
            if os.path.islink(path):
                raise BadInput(f"{out} holds {n}, a symbolic link")
            if n not in names or not os.path.isfile(path):
                raise BadInput(f"{out} holds {n}, which this build does not write")
    tmp = tempfile.mkdtemp(prefix="mkholo-")
    try:
        stage = os.path.join(tmp, "out")
        os.mkdir(stage)
        for name, etitle, body in entries:
            try:
                rimg_data(rimg, tmp, body, "text", name[:-4], etitle, os.path.join(stage, name))
            except BadInput as e:
                raise BadInput(f"{name}: {e}")
        rimg_data(rimg, tmp, label_payload(names[:-1]), "label", base.upper(), title,
                  os.path.join(stage, LABEL))
        check_folder(rimg, stage, base)
        os.makedirs(out, exist_ok=True)
        for n in names:
            write_new(os.path.join(out, n), read_bytes(os.path.join(stage, n)))
    finally:
        shutil.rmtree(tmp)
    return names


def title_ok(field):
    """title_ok() of holoitem.c: 0 to 63 printable bytes, then NUL to the field's end."""
    nul = field.find(b"\0")
    return 0 <= nul <= TITLE_MAX and printable(field[:nul]) and not any(field[nul:])


RIMG_NAMES = {"io": "short"}


def validate_item(rimg, data, kind):
    """Mirrors item_open() of src/holo/holoitem.c check for check.

    Returns (title, payload) or raises TapeError with the C error name.
    """
    size = len(data)
    if size > FILE_MAX:
        raise TapeError("toobig", "item file is too large")
    if size < FILE_MIN:
        raise TapeError("short", "item file is too short")
    try:
        h = rimg.validate(data, magic="ROBCO78")
    except rimg.RimgError as e:
        name = rimg.ERR_NAMES[e.code]
        raise TapeError(RIMG_NAMES.get(name, name), {
            "magic": "not a holotape item", "version": "unsupported item header",
            "size": "item size does not match the file", "bounds": "bad data block or memory size",
            "abi": "unsupported item version", "crc": "item is damaged",
        }.get(name, "item file is too short"))
    if h["subtype"] != kind:
        raise TapeError("kind", "wrong kind of item")
    d = rimg.parse_data(data)
    if d["format"] != 0:
        raise TapeError("format", "item needs a newer system")
    top = rimg.TEXT_MAX if kind == KIND_TEXT else rimg.LABEL_MAX
    off, ln = d["data_offset"], d["data_size"]
    if not 1 <= ln <= top or off > size or ln > size - off:
        raise TapeError("payload", "item payload has a bad size")
    field = data[rimg.META_OFFSET:rimg.META_OFFSET + TITLE_FIELD]
    if not title_ok(field):
        raise TapeError("title", "item title is not plain text")
    return field.split(b"\0", 1)[0].decode("ascii"), data[off:off + ln]


def label_order(rimg, payload):
    """The names of [items] by key, as hi_label_open() reads them, or None if it does not parse."""
    keys = rimg.ini_keys(payload)
    if keys is None:
        return None
    last = {(s, k): v for s, k, v in keys}
    if last.get((b"", b"version")) != b"1":
        return []
    # The rules of check_label() in rimg.py, with the key in the message.
    start = last.get((b"tape", b"start"))
    if start is not None and (not rimg.item_file_name(start)
                              or not item_file_ok(start.decode("ascii"))):
        raise TapeError("label", f"key start of [tape] is {start!r}, which is no NAME.HTP")
    order = []
    for i in range(1, ORDER_MAX + 1):
        v = last.get((b"items", b"%d" % i))
        if v is None:
            continue
        if not rimg.item_file_name(v) or not item_file_ok(v.decode("ascii")):
            raise TapeError("label", f"key {i} of [items] is {v!r}, which is no NAME.HTP")
        name = v.decode("ascii").upper()
        if name in order:
            raise TapeError("label", f"key {i} of [items] names {name} a second time")
        order.append(name)
    return order


def tape_order(names, label):
    """hi_order() for items that are all kind 4: the label's names first, the rest by name."""
    out = []
    for n in label:
        match = next((x for x in names if x.upper() == n), None)
        if match is not None and match not in out:
            out.append(match)
    rest = sorted((x for x in names if x not in out), key=lambda x: x.upper().encode("ascii"))
    return (out + rest)[:ITEMS_MAX]


def check_folder(rimg, folder, base=None):
    """Validates a tape folder. Returns (title, [(name, title, size)]) in the tape's order.

    Raises TapeError with the path of the first bad file in its message.
    """
    base = base or os.path.basename(os.path.normpath(folder))
    if not folder_name_ok(base):
        raise TapeError("folder", f"{folder}: no tape folder name")
    items, title, label = {}, "", []
    for n in sorted(os.listdir(folder)):
        path = os.path.join(folder, n)
        if not n.upper().endswith(".HTP") or not os.path.isfile(path):
            raise TapeError("file", f"{path}: no .HTP item")
        if not item_file_ok(n):
            raise TapeError("file", f"{path}: no item name a terminal lists")
        data = read_bytes(path)
        is_label = n.upper() == LABEL and len(data) >= 0x4C and data[0x48] == KIND_LABEL
        try:
            t, pl = validate_item(rimg, data, KIND_LABEL if is_label else KIND_TEXT)
        except TapeError as e:
            raise TapeError(e.name, f"{path}: {e.name}: {e}")
        if is_label:
            title = t
            try:
                label = label_order(rimg, pl)
            except TapeError as e:
                raise TapeError(e.name, f"{path}: {e}")
            if label is None:
                raise TapeError("label", f"{path}: the label does not parse as INI text")
            present = {x.upper() for x in os.listdir(folder)} - {LABEL}
            for name in label:
                if name not in present:
                    raise TapeError("label", f"{path}: the label names {name},"
                                             " which is not in the tape")
        else:
            items[n] = (t, len(pl))
    if len(items) > ITEMS_MAX:
        raise TapeError("count", f"{folder}: {len(items)} items, more than {ITEMS_MAX}")
    order = tape_order(list(items), label)
    # With no label, or a label with an empty title, a terminal shows the
    # folder's name as the title.
    return title or base.upper(), [(n, items[n][0], items[n][1]) for n in order]


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print(f"mkholo: usage error: {message}", file=sys.stderr)
        sys.exit(EX_USAGE)


def main(argv=None):
    p = Parser(prog="mkholo", description="Build, list and check UOS tape folders.")
    sub = p.add_subparsers(dest="cmd", parser_class=Parser)
    sub.required = True
    b = sub.add_parser("build", help="build a tape folder from a folder of .TXT files")
    b.add_argument("--title", required=True)
    b.add_argument("--out", required=True, metavar="FOLDER")
    b.add_argument("--rimg", metavar="PATH")
    b.add_argument("source", metavar="SOURCE")
    li = sub.add_parser("list", help="show a tape's title and items")
    li.add_argument("--rimg", metavar="PATH")
    li.add_argument("tape", metavar="FOLDER")
    c = sub.add_parser("check", help="validate tape folders")
    c.add_argument("--rimg", metavar="PATH")
    c.add_argument("tapes", nargs="+", metavar="FOLDER")
    args = p.parse_args(argv)

    try:
        rimg = load_rimg(args.rimg)
    except RimgMissing as e:
        print(f"mkholo: error: {e}", file=sys.stderr)
        return EX_RIMG

    try:
        if args.cmd == "build":
            if not os.path.isdir(args.source):
                print(f"mkholo: error: {args.source}: not a folder", file=sys.stderr)
                return EX_IO
            names = build_tape(rimg, args.title, args.source, args.out)
            print(f"{args.out}: {len(names) - 1} items and a label")
        elif args.cmd == "list":
            if not os.path.isdir(args.tape):
                print(f"mkholo: error: {args.tape}: not a folder", file=sys.stderr)
                return EX_IO
            title, items = check_folder(rimg, args.tape)
            print(f"title: {title}")
            for i, (name, t, size) in enumerate(items, 1):
                print(f"{i:02d}  {name}  {t}  ({size} bytes)")
        else:
            rc = EX_OK
            # A missing folder is an I/O error, as for build and list. It
            # wins over an invalid tape, and the other folders are still
            # checked.
            missing = False
            for path in args.tapes:
                if not os.path.isdir(path):
                    print(f"mkholo: error: {path}: not a folder", file=sys.stderr)
                    missing = True
                    continue
                try:
                    check_folder(rimg, path)
                    print(f"{path}: ok")
                except TapeError as e:
                    print(str(e))
                    rc = EX_BAD
            return EX_IO if missing else rc
    except BadInput as e:
        print(f"mkholo: error: {e}", file=sys.stderr)
        return EX_BAD
    except TapeError as e:
        print(f"mkholo: error: {e}", file=sys.stderr)
        return EX_BAD
    except OSError as e:
        print(f"mkholo: error: {e.filename}: {e.strerror}", file=sys.stderr)
        return EX_IO
    return EX_OK


if __name__ == "__main__":
    sys.exit(main())
