"""tools/mkholo.py: building, listing, checking, every bad input, and agreement with the C validator.

ROBCO_CORE (default: external/robco-core) and HOLO_CHECK (default:
build/host/holocheck, built from tests/host/holocheck.c by make test-tools)
override the paths.
"""

import os
import struct
import subprocess
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import mkholo  # noqa: E402

CORE = os.environ.get("ROBCO_CORE", os.path.join(ROOT, "external", "robco-core"))
RIMG = os.path.join(CORE, "tools", "rimg.py")
CHECK = os.environ.get("HOLO_CHECK", os.path.join(ROOT, "build", "host", "holocheck"))
CARD = os.path.join(ROOT, "card", "UOS", "HOLO")
SOURCES = os.path.join(ROOT, "tools", "holotapes")
SAMPLES = {
    "TECHLOG": "Alder Creek technician's log",
    "PROCS": "Alder Creek operating procedures",
    "STORY": "The rake with the longer handle",
}
DATA_END = 0x140


@pytest.fixture(scope="module")
def rimg():
    assert os.path.isfile(RIMG), "set ROBCO_CORE to a RobCo-Core checkout"
    return mkholo.load_rimg(RIMG)


def run(*args, env=None):
    return subprocess.run([sys.executable, os.path.join(ROOT, "tools", "mkholo.py"), *args],
                          capture_output=True, text=True, env=env)


def write(folder, files):
    folder.mkdir(exist_ok=True)
    for name, data in files.items():
        (folder / name).write_bytes(data if isinstance(data, bytes) else data.encode())
    return folder


def build(tmp_path, files, title="A tape", out="T"):
    src = write(tmp_path / "src", files)
    return run("build", "--rimg", RIMG, "--title", title, "--out", str(tmp_path / out), str(src))


def holocheck(mode, paths):
    """Runs the C validator: one result name per file."""
    assert os.access(CHECK, os.X_OK), f"build {CHECK} first"
    r = subprocess.run([CHECK, mode, *paths], capture_output=True, text=True)
    assert r.returncode in (0, 1), r.stderr
    return [line.rsplit(" ", 1)[1] for line in r.stdout.splitlines()]


def py_name(rimg, data, kind):
    try:
        mkholo.validate_item(rimg, data, kind)
        return "ok"
    except mkholo.TapeError as e:
        return e.name


def files_of(folder):
    return {n: (folder / n).read_bytes() for n in sorted(os.listdir(folder))}


# ---- Build, list, check ----

def test_build_list_check(tmp_path):
    r = build(tmp_path, {"B.TXT": "Second\nbody two\n", "A.TXT": "First\r\nbody one\r\n"})
    assert r.returncode == 0, r.stderr
    tape = tmp_path / "T"
    assert sorted(os.listdir(tape)) == ["A.HTP", "B.HTP", "TAPE.HTP"]
    r = run("list", "--rimg", RIMG, str(tape))
    assert r.returncode == 0, r.stderr
    assert r.stdout == ("title: A tape\n"
                        "01  A.HTP  First  (10 bytes)\n"
                        "02  B.HTP  Second  (9 bytes)\n")
    r = run("check", "--rimg", RIMG, str(tape))
    assert r.returncode == 0 and r.stdout == f"{tape}: ok\n", r.stdout
    assert holocheck("text", [str(tape / "A.HTP"), str(tape / "B.HTP")]) == ["ok", "ok"]
    assert holocheck("label", [str(tape / "TAPE.HTP")]) == ["ok"]


def test_item_bytes(tmp_path, rimg):
    assert build(tmp_path, {"A.TXT": "One\nxy"}).returncode == 0
    data = (tmp_path / "T" / "A.HTP").read_bytes()
    assert len(data) == DATA_END + 2
    assert struct.unpack_from("<I", data, 0)[0] == 0xEAFFFFFE
    assert not any(data[4:0x20])
    h = rimg.parse_header(data)
    assert h["magic"] == b"ROBCO78\0" and h["subtype"] == 4 and h["flags"] == 1
    assert h["load_addr"] == 0 and h["mem_size"] == h["file_size"] == len(data)
    assert h["abi_version"] == 1 << 16 and h["name"].rstrip(b"\0") == b"A"
    assert data[0x60:0xA0] == b"One".ljust(64, b"\0")
    d = rimg.parse_data(data)
    assert (d["data_offset"], d["data_size"], d["format"], d["flags"], d["rate"]) == \
        (DATA_END, 2, 0, 0, 0)
    assert data[DATA_END:] == b"xy"


def test_label_bytes(tmp_path, rimg):
    assert build(tmp_path, {"B.TXT": "Bee\nb", "A.TXT": "Ay\na"}).returncode == 0
    data = (tmp_path / "T" / "TAPE.HTP").read_bytes()
    h = rimg.parse_header(data)
    assert h["subtype"] == 5 and h["name"].rstrip(b"\0") == b"T"
    assert data[0x60:0xA0] == b"A tape".ljust(64, b"\0")
    pl = b"version = 1\n\n[items]\n1 = A.HTP\n2 = B.HTP\n"
    d = rimg.parse_data(data)
    assert (d["data_offset"], d["data_size"], d["format"]) == (DATA_END, len(pl), 0)
    assert data[DATA_END:] == pl
    r = subprocess.run([sys.executable, RIMG, "info", str(tmp_path / "T" / "TAPE.HTP")],
                       capture_output=True, text=True)
    assert "kind=label" in r.stdout and "title=A tape" in r.stdout


def test_order_file(tmp_path):
    r = build(tmp_path, {"ORDER.TXT": "# comment\n\nZ.TXT Last file first\nA.TXT  Then A\n",
                         "A.TXT": "a body\n", "Z.TXT": "z body\n"})
    assert r.returncode == 0, r.stderr
    r = run("list", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.stdout.splitlines()[1:] == ["01  Z.HTP  Last file first  (7 bytes)",
                                         "02  A.HTP  Then A  (7 bytes)"]


@pytest.mark.parametrize("files,msg", [
    ({"ORDER.TXT": "A.TXT\n", "A.TXT": "x"}, "expected FILE.TXT and an entry title"),
    ({"ORDER.TXT": "B.TXT Bee\n", "A.TXT": "x"}, "B.TXT is not a .TXT file"),
    ({"ORDER.TXT": "A.TXT a\nA.TXT b\n", "A.TXT": "x"}, "listed twice"),
    ({"ORDER.TXT": "A.TXT a\n", "A.TXT": "x", "B.TXT": "y"}, "B.TXT is not listed"),
    ({"ORDER.TXT": "A.TXT " + "n" * 63 + "\n", "A.TXT": "x"}, None),
    ({"ORDER.TXT": "A.TXT " + "n" * 64 + "\n", "A.TXT": "x"}, "64 characters, more than 63"),
    ({"ORDER.TXT": "A.TXT caf\xe9\n".encode("latin-1"), "A.TXT": "x"}, "not plain ASCII"),
    ({"A.TXT": "Title\nbad \xe9 byte".encode("latin-1")}, "byte 0xe9 at offset 4"),
    ({"A.TXT": b"Title\nnul\0"}, "byte 0x00 at offset 3"),
    ({"A.TXT": "caf\xe9\nbody".encode("latin-1")}, "entry title is empty or not printable"),
    ({"A.TXT": "\nbody"}, "entry title is empty"),
    ({"A.TXT": "T\n"}, "payload is 0 bytes"),
    ({"A.TXT": "x" * 64 + "\nbody"}, "64 characters, more than 63"),
    ({"README": "not a text file"}, "no .TXT files"),
])
def test_bad_folders(tmp_path, files, msg):
    r = build(tmp_path, files)
    if msg is None:
        assert r.returncode == 0, r.stderr
    else:
        assert r.returncode == mkholo.EX_BAD, r.stderr
        assert msg in r.stderr
        assert not (tmp_path / "T").exists()


# ---- Refusals ----

@pytest.mark.parametrize("name,msg", [
    ("TAPE.TXT", "TAPE.TXT: the name TAPE is the label's"),
    ("tape.txt", "tape.txt: the name TAPE is the label's"),
    ("NINECHARS.TXT", "NINECHARS.TXT: no valid item name"),
    ("A+B.TXT", "A+B.TXT: no valid item name"),
    ("BANG!.TXT", "BANG!.TXT: no valid item name"),
    ("A$B.TXT", "A$B.TXT: no valid item name"),
    ("A#.TXT", "A#.TXT: no valid item name"),
])
def test_bad_item_names(tmp_path, name, msg):
    r = build(tmp_path, {name: "T\nbody", "OK.TXT": "T\nbody"})
    assert r.returncode == mkholo.EX_BAD and msg in r.stderr, r.stderr
    assert not (tmp_path / "T").exists()


def test_item_names_in_any_case_are_written_upper_case(tmp_path):
    r = build(tmp_path, {"a_-9.txt": "T\nbody"})
    assert r.returncode == 0, r.stderr
    assert sorted(os.listdir(tmp_path / "T")) == ["A_-9.HTP", "TAPE.HTP"]


def test_33_texts_are_refused(tmp_path):
    r = build(tmp_path, {f"E{i:02d}.TXT": f"E{i}\nbody" for i in range(33)})
    assert r.returncode == mkholo.EX_BAD and "33 texts, more than 32" in r.stderr


def test_32_texts_keep_the_source_order(tmp_path):
    names = [f"E{i:02d}" for i in range(32)]
    order = "".join(f"{n}.TXT Entry {n}\n" for n in reversed(names))
    files = {f"{n}.TXT": f"body {n}\n" for n in names}
    files["ORDER.TXT"] = order
    r = build(tmp_path, files)
    assert r.returncode == 0, r.stderr
    pl = (tmp_path / "T" / "TAPE.HTP").read_bytes()[DATA_END:]
    assert b"31 = E01.HTP\n" in pl and b"E00" not in pl
    r = run("list", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 0, r.stderr
    got = [line.split()[1] for line in r.stdout.splitlines()[1:]]
    assert got == [f"{n}.HTP" for n in reversed(names)]


def test_largest_text(tmp_path):
    r = build(tmp_path, {"ORDER.TXT": "A.TXT Big\n", "A.TXT": "x" * 32768})
    assert r.returncode == 0, r.stderr
    assert holocheck("text", [str(tmp_path / "T" / "A.HTP")]) == ["ok"]
    r = build(tmp_path, {"ORDER.TXT": "A.TXT Big\n", "A.TXT": "x" * 32769}, out="U")
    assert r.returncode == mkholo.EX_BAD
    assert "text is 32769 bytes, longer than 32768" in r.stderr


def test_lone_carriage_return(tmp_path):
    r = build(tmp_path, {"A.TXT": "T\nab\rc\r\n"})
    assert r.returncode == mkholo.EX_BAD and "byte 0x0d at offset 2 is not text" in r.stderr


@pytest.mark.parametrize("title,msg", [
    ("", "tape title is empty"),
    ("t" * 63, None),
    ("t" * 64, "64 characters, more than 63"),
    ("caf\xe9", "not ASCII"),
    ("tab\there", "not printable"),
])
def test_tape_titles(tmp_path, title, msg):
    r = build(tmp_path, {"A.TXT": "T\nbody"}, title=title)
    if msg is None:
        assert r.returncode == 0, r.stderr
    else:
        assert r.returncode == mkholo.EX_BAD and msg in r.stderr


@pytest.mark.parametrize("out", ["NINECHARS", "A.B", "A B", "A+", "-", "-A", "_X"])
def test_bad_output_folder_names(tmp_path, out):
    r = build(tmp_path, {"A.TXT": "T\nbody"}, out=out)
    assert r.returncode == mkholo.EX_BAD and "no tape folder name" in r.stderr
    assert not (tmp_path / out).exists()


def test_output_folder_with_other_files(tmp_path):
    write(tmp_path / "T", {"README": "keep me"})
    r = build(tmp_path, {"A.TXT": "T\nbody"})
    assert r.returncode == mkholo.EX_BAD and "README" in r.stderr
    assert os.listdir(tmp_path / "T") == ["README"]


def test_output_folder_with_an_item_the_build_does_not_write(tmp_path):
    write(tmp_path / "T", {"OLD.HTP": "old item"})
    r = build(tmp_path, {"A.TXT": "T\nbody"})
    assert r.returncode == mkholo.EX_BAD and "OLD.HTP" in r.stderr
    assert os.listdir(tmp_path / "T") == ["OLD.HTP"]


def test_output_folder_with_an_older_build_is_replaced(tmp_path):
    assert build(tmp_path, {"A.TXT": "Old\nold body"}).returncode == 0
    r = build(tmp_path, {"A.TXT": "New\nnew body"})
    assert r.returncode == 0, r.stderr
    fresh = build(tmp_path, {"A.TXT": "New\nnew body"}, out="FRESH/T")
    assert fresh.returncode == 0
    assert files_of(tmp_path / "T") == files_of(tmp_path / "FRESH" / "T")


def sealed_label(rimg, payload, monkeypatch):
    """A label item with a valid CRC that `rimg.py data` would refuse to build."""
    monkeypatch.setattr(rimg, "check_label", lambda payload: None)
    return rimg.data_item(payload, 5, name="T", title="A tape")


@pytest.mark.parametrize("payload, key", [
    (b"version = 1\n\n[items]\n1 = Q.TXT\n", "1"),
    (b"version = 1\n\n[tape]\nstart = NOPE\n\n[items]\n1 = A.HTP\n", "start"),
    (b"version = 1\n\n[items]\n1 = A.HTP\n2 = a.htp\n", "2"),
])
def test_check_refuses_a_label_the_build_refuses(tmp_path, rimg, monkeypatch, payload, key):
    assert build(tmp_path, {"A.TXT": "T\nbody"}).returncode == 0
    (tmp_path / "T" / "TAPE.HTP").write_bytes(sealed_label(rimg, payload, monkeypatch))
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == mkholo.EX_BAD, r.stdout
    assert f"key {key}" in r.stdout, r.stdout


def test_output_folder_with_a_link_is_refused(tmp_path):
    outside = tmp_path / "outside"
    outside.write_bytes(b"keep me")
    (tmp_path / "T").mkdir()
    os.symlink(outside, tmp_path / "T" / "A.HTP")
    r = build(tmp_path, {"A.TXT": "T\nbody"})
    assert r.returncode == mkholo.EX_BAD and "A.HTP" in r.stderr and "link" in r.stderr
    assert outside.read_bytes() == b"keep me"
    assert os.listdir(tmp_path / "T") == ["A.HTP"]


def test_output_folder_that_is_a_link_is_refused(tmp_path):
    (tmp_path / "real").mkdir()
    (tmp_path / "LINK").symlink_to(tmp_path / "real")
    r = build(tmp_path, {"A.TXT": "T\nbody"}, out="LINK")
    assert r.returncode == mkholo.EX_BAD and "link" in r.stderr
    assert os.listdir(tmp_path / "real") == []


def test_output_is_a_file(tmp_path):
    (tmp_path / "T").write_bytes(b"x")
    r = build(tmp_path, {"A.TXT": "T\nbody"})
    assert r.returncode == mkholo.EX_BAD and "not a folder" in r.stderr


def test_two_builds_give_the_same_bytes(tmp_path):
    files = {"A.TXT": "One\nab\n", "B.TXT": "Two\ncd"}
    assert build(tmp_path, files, out="X").returncode == 0
    assert build(tmp_path, files, out="Y").returncode == 0
    a, b = files_of(tmp_path / "X"), files_of(tmp_path / "Y")
    assert sorted(a) == ["A.HTP", "B.HTP", "TAPE.HTP"]
    # The label's header name is the folder name, so only it differs.
    for n in ("A.HTP", "B.HTP"):
        assert a[n] == b[n]
    assert a["TAPE.HTP"][DATA_END:] == b["TAPE.HTP"][DATA_END:]


# ---- check ----

def test_check_reports_damage(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody"})
    item = tmp_path / "T" / "A.HTP"
    data = bytearray(item.read_bytes())
    data[-1] ^= 0x20
    item.write_bytes(bytes(data))
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and r.stdout == f"{item}: crc: item is damaged\n", r.stdout


def test_check_refuses_a_file_that_is_no_item(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody"})
    (tmp_path / "T" / "NOTES.TXT").write_bytes(b"x")
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and "NOTES.TXT: no .HTP item" in r.stdout


@pytest.mark.parametrize("name", ["TOOLONGNAME.HTP", "BANG!.HTP", "A$B.HTP"])
def test_check_and_list_refuse_an_item_name_a_terminal_does_not_list(tmp_path, name):
    build(tmp_path, {"A.TXT": "T\nbody"})
    (tmp_path / "T" / name).write_bytes((tmp_path / "T" / "A.HTP").read_bytes())
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and f"{name}: no item name a terminal lists" in r.stdout, r.stdout
    r = run("list", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and name in r.stderr and r.stdout == "", r.stdout


@pytest.mark.parametrize("payload, key", [
    (b"version = 1\n\n[items]\n1 = BANG!.HTP\n", "1"),
    (b"version = 1\n\n[tape]\nstart = A#.HTP\n\n[items]\n1 = A.HTP\n", "start"),
])
def test_check_refuses_a_label_name_a_terminal_does_not_list(tmp_path, rimg, monkeypatch,
                                                             payload, key):
    assert build(tmp_path, {"A.TXT": "T\nbody"}).returncode == 0
    (tmp_path / "T" / "TAPE.HTP").write_bytes(sealed_label(rimg, payload, monkeypatch))
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == mkholo.EX_BAD and f"key {key}" in r.stdout, r.stdout


def test_check_refuses_a_missing_name(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody", "B.TXT": "T\nbody"})
    os.remove(tmp_path / "T" / "B.HTP")
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and "the label names B.HTP, which is not in the tape" in r.stdout


def test_a_tape_with_no_label_is_valid_and_takes_its_folder_name(tmp_path):
    # The format lets a tape go without a label: a terminal shows the
    # folder's name as the title and lists the items by name.
    build(tmp_path, {"B.TXT": "Second\nbody", "A.TXT": "First\nbody"})
    os.remove(tmp_path / "T" / "TAPE.HTP")
    tape = str(tmp_path / "T")
    r = run("check", "--rimg", RIMG, tape)
    assert r.returncode == mkholo.EX_OK and r.stdout == f"{tape}: ok\n", (r.stdout, r.stderr)
    r = run("list", "--rimg", RIMG, tape)
    assert r.returncode == mkholo.EX_OK, (r.stdout, r.stderr)
    lines = r.stdout.splitlines()
    assert lines[0] == "title: T"
    assert [x.split()[1] for x in lines[1:]] == ["A.HTP", "B.HTP"]


def test_check_of_a_missing_folder_is_an_io_error(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody"})
    missing = str(tmp_path / "NOPE")
    r = run("check", "--rimg", RIMG, missing)
    assert r.returncode == mkholo.EX_IO, (r.returncode, r.stdout, r.stderr)
    assert r.stderr == f"mkholo: error: {missing}: not a folder\n"
    # A missing folder beside a good tape: the good one is still checked.
    good = str(tmp_path / "T")
    r = run("check", "--rimg", RIMG, missing, good)
    assert r.returncode == mkholo.EX_IO and f"{good}: ok" in r.stdout


def test_check_refuses_a_wrong_kind(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody"})
    os.rename(tmp_path / "T" / "TAPE.HTP", tmp_path / "T" / "L.HTP")
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and "L.HTP: kind:" in r.stdout


def test_check_refuses_a_label_that_does_not_parse(tmp_path, rimg):
    build(tmp_path, {"A.TXT": "T\nbody"})
    label = tmp_path / "T" / "TAPE.HTP"
    data = bytearray(label.read_bytes())
    data[DATA_END:DATA_END + 3] = b"[[["
    label.write_bytes(rimg.seal(bytes(data)))
    r = run("check", "--rimg", RIMG, str(tmp_path / "T"))
    assert r.returncode == 1 and "TAPE.HTP: the label does not parse" in r.stdout


def test_check_refuses_a_bad_folder_name(tmp_path):
    build(tmp_path, {"A.TXT": "T\nbody"})
    os.rename(tmp_path / "T", tmp_path / "NINECHARS")
    r = run("check", "--rimg", RIMG, str(tmp_path / "NINECHARS"))
    assert r.returncode == 1 and "no tape folder name" in r.stdout


# ---- C and Python agree ----

def test_every_single_byte_change_is_refused(tmp_path, rimg):
    """The C validator and the Python check agree on every mutated byte, and both refuse it."""
    assert build(tmp_path, {"A.TXT": "One\nab\n", "B.TXT": "Two\ncd"}).returncode == 0
    mdir = tmp_path / "m"
    mdir.mkdir()
    for name, mode, kind in (("A.HTP", "text", 4), ("TAPE.HTP", "label", 5)):
        good = (tmp_path / "T" / name).read_bytes()
        assert holocheck(mode, [str(tmp_path / "T" / name)]) == ["ok"]
        paths, expect = [], []
        for i in range(len(good)):
            for delta in (0x01, 0x80):
                data = bytearray(good)
                data[i] ^= delta
                p = mdir / f"{mode}_{i}_{delta}.HTP"
                p.write_bytes(bytes(data))
                paths.append(str(p))
                expect.append(py_name(rimg, bytes(data), kind))
        got = holocheck(mode, paths)
        assert len(got) == len(paths)
        assert "ok" not in got
        assert got == expect


def test_c_and_python_agree_on_crafted_errors(tmp_path, rimg):
    """Resealed structural damage: both validators give the same error name."""
    assert build(tmp_path, {"A.TXT": "One\nab\n"}).returncode == 0
    good = bytearray((tmp_path / "T" / "A.HTP").read_bytes())
    cases = {
        "kind": (0x48, struct.pack("<I", 5)),
        "bounds": (0x30, struct.pack("<I", 0x800000)),
        "abi": (0x40, struct.pack("<I", 2 << 16)),
        "version": (0x28, struct.pack("<H", 2)),
        "format": (0x128, struct.pack("<H", 1)),
        "title": (0x60 + 63, b"x"),
    }
    paths, names = [], []
    for name, (off, raw) in cases.items():
        data = bytearray(good)
        data[off:off + len(raw)] = raw
        struct.pack_into("<I", data, 0x3C, rimg.image_crc(data, len(data)))
        assert py_name(rimg, bytes(data), 4) == name
        p = tmp_path / f"{name}.HTP"
        p.write_bytes(bytes(data))
        paths.append(str(p))
        names.append(name)
    # A text payload of 32769 bytes, built by hand: rimg.py refuses it.
    big = rimg.data_item(b"x" * 32768, 4, "BIG", title="Big") + b"x"
    big = bytearray(big)
    struct.pack_into("<I", big, 0x34, len(big))
    struct.pack_into("<I", big, 0x38, len(big))
    struct.pack_into("<I", big, 0x124, 32769)
    struct.pack_into("<I", big, 0x3C, rimg.image_crc(big, len(big)))
    assert py_name(rimg, bytes(big), 4) == "payload"
    p = tmp_path / "payload.HTP"
    p.write_bytes(bytes(big))
    paths.append(str(p))
    names.append("payload")
    # A file over 64 KiB.
    p = tmp_path / "toobig.HTP"
    p.write_bytes(bytes(good) + bytes(65537 - len(good)))
    assert py_name(rimg, p.read_bytes(), 4) == "toobig"
    paths.append(str(p))
    names.append("toobig")
    assert holocheck("text", paths) == names


# ---- rimg.py lookup ----

def test_usage_and_io_errors(tmp_path):
    assert run().returncode == mkholo.EX_USAGE
    assert run("build", "x").returncode == mkholo.EX_USAGE
    assert run("bogus").returncode == mkholo.EX_USAGE
    r = run("build", "--rimg", RIMG, "--title", "t", "--out", str(tmp_path / "O"),
            str(tmp_path / "nope"))
    assert r.returncode == mkholo.EX_IO and "not a folder" in r.stderr
    r = run("list", "--rimg", RIMG, str(tmp_path / "nope"))
    assert r.returncode == mkholo.EX_IO


def test_list_finds_rimg_in_the_checkout():
    env = {"PATH": os.environ.get("PATH", "")}
    r = run("list", os.path.join(CARD, "STORY"), env=env)
    assert r.returncode == 0, r.stderr
    assert r.stdout.startswith("title: The rake with the longer handle\n")


def test_rimg_not_found(tmp_path):
    tools = tmp_path / "tools"
    tools.mkdir()
    tool = tools / "mkholo.py"
    tool.write_bytes(open(os.path.join(ROOT, "tools", "mkholo.py"), "rb").read())
    env = {"PATH": os.environ.get("PATH", "")}
    for args in (["list", "x"], ["check", "x"],
                 ["build", "--title", "t", "--out", "o", str(tmp_path)]):
        r = subprocess.run([sys.executable, str(tool), *args], capture_output=True, text=True,
                           env=env)
        assert r.returncode == mkholo.EX_RIMG
        assert r.stderr == ("mkholo: error: rimg.py not found: give --rimg, set ROBCO_CORE, "
                            "or run from a UOS checkout\n")


def test_missing_rimg_option_does_not_fall_back(tmp_path):
    # The checkout has the submodule, yet a typed --rimg path is never replaced.
    missing = str(tmp_path / "nope" / "rimg.py")
    env = {"PATH": os.environ.get("PATH", "")}
    r = run("list", "--rimg", missing, os.path.join(CARD, "STORY"), env=env)
    assert r.returncode == mkholo.EX_RIMG
    assert r.stderr == f"mkholo: error: --rimg {missing}: no such file\n"
    assert r.stdout == ""


def test_empty_rimg_option_does_not_fall_back():
    env = {"PATH": os.environ.get("PATH", "")}
    r = run("list", "--rimg", "", os.path.join(CARD, "STORY"), env=env)
    assert r.returncode == mkholo.EX_RIMG
    assert r.stderr == "mkholo: error: --rimg : no such file\n"
    assert r.stdout == ""


def test_empty_robco_core_counts_as_not_set():
    env = {"PATH": os.environ.get("PATH", ""), "ROBCO_CORE": ""}
    r = run("list", os.path.join(CARD, "STORY"), env=env)
    assert r.returncode == 0, r.stderr
    assert r.stdout.startswith("title: The rake with the longer handle\n")


def test_robco_core_without_rimg(tmp_path):
    env = {"PATH": os.environ.get("PATH", ""), "ROBCO_CORE": str(tmp_path)}
    r = run("list", os.path.join(CARD, "STORY"), env=env)
    assert r.returncode == mkholo.EX_RIMG
    want = os.path.join(str(tmp_path), "tools", "rimg.py")
    assert r.stderr == f"mkholo: error: ROBCO_CORE is set and {want} does not exist\n"


def test_usage_shows_rimg_on_every_command():
    for cmd in ("build", "list", "check"):
        r = run(cmd)
        assert r.returncode == mkholo.EX_USAGE and "[--rimg PATH]" in r.stderr, r.stderr
    with open(os.path.join(ROOT, "tools", "mkholo.py")) as f:
        assert "mkholo.py list [--rimg PATH] FOLDER" in f.read()


# ---- The shipped tapes ----

def test_card_holo_holds_only_tapes(rimg):
    names = os.listdir(CARD)
    assert names
    for n in names:
        path = os.path.join(CARD, n)
        if os.path.isdir(path):
            r = run("check", "--rimg", RIMG, path)
            assert r.returncode == 0, r.stdout
        else:
            assert n.endswith(".HTP"), n
            with open(path, "rb") as f:
                assert py_name(rimg, f.read(), 4) == "ok", n


@pytest.mark.parametrize("tape", sorted(SAMPLES))
def test_shipped_tapes_match_sources(tmp_path, tape):
    shipped = os.path.join(CARD, tape)
    out = tmp_path / tape
    r = run("build", "--rimg", RIMG, "--title", SAMPLES[tape], "--out", str(out),
            os.path.join(SOURCES, tape))
    assert r.returncode == 0, r.stderr
    assert sorted(os.listdir(out)) == sorted(os.listdir(shipped))
    for n in os.listdir(out):
        with open(out / n, "rb") as a, open(os.path.join(shipped, n), "rb") as b:
            assert a.read() == b.read(), f"{tape}/{n} is stale: rebuild it from tools/holotapes/{tape}"
    items = [os.path.join(shipped, n) for n in os.listdir(shipped) if n != "TAPE.HTP"]
    assert holocheck("text", items) == ["ok"] * len(items)
    assert holocheck("label", [os.path.join(shipped, "TAPE.HTP")]) == ["ok"]


def test_shipped_tapes_are_all_listed():
    assert sorted(os.listdir(CARD)) == sorted(SAMPLES)
    items = labels = 0
    for t in SAMPLES:
        for n in os.listdir(os.path.join(CARD, t)):
            if n == "TAPE.HTP":
                labels += 1
            else:
                items += 1
    assert (items, labels) == (12, 3)
