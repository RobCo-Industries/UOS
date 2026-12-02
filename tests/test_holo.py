"""The holotape reader on tape folders and loose text items: the three shipped tapes,
every item in the pager, a damaged item, a damaged label, a loose item, a folder of a
bad name, a card with no tapes, no HOLO folder, no card, more tapes than one screen
and than the list holds, a tape of 32 items and one of 40, the largest item with its
load time, no memory, BACK during a listing, and held keys."""

import os
import re
import sys
import time

from uos import (FILLER, ROOT,
                 TIMEOUT, alone, answer, batch, card, card_tree, check_golden, dump_until,
                 events, key, wait_marker, wait_ready)

sys.path.insert(0, os.path.join(ROOT, "tools"))
import mkholo  # noqa: E402

RIMG = mkholo.load_rimg(os.path.join(ROOT, "external", "robco-core", "tools", "rimg.py"))
HOLO = os.path.join(ROOT, "card", "UOS", "HOLO")
NAMES = ("PROCS", "STORY", "TECHLOG")
SHIPPED = {n: {f: open(os.path.join(HOLO, n, f), "rb").read()
               for f in sorted(os.listdir(os.path.join(HOLO, n)))} for n in NAMES}
# The order and titles a terminal shows, from the tool that checks a tape.
ORDER = {n: mkholo.check_folder(RIMG, os.path.join(HOLO, n)) for n in NAMES}
TITLES = {n: ORDER[n][0] for n in NAMES}
# The window of the list, src/holo/holoread.h.
LIST_ROWS = 25


def text_item(title, body, name="X"):
    return RIMG.data_item(body, 4, name=name, title=title)


def holo_state(vm, settle=True):
    """`holo state` as a dict, once every input event and posted call has run and
    no scan, listing or load is in progress."""
    deadline = time.monotonic() + TIMEOUT
    while True:
        line = answer(vm, "holo state")[0]
        f = dict(x.split("=", 1) for x in line.split()[1:])
        if not settle or f["pending"] == "0":
            return f
        assert time.monotonic() < deadline, line
        time.sleep(0.05)


def unquote(f):
    f["title"] = re.sub(r"%([0-9A-F]{2})", lambda m: chr(int(m.group(1), 16)), f["title"])
    return f


def tape_list(vm):
    return [unquote(dict(x.split("=", 1) for x in line.split()[1:]))
            for line in answer(vm, "holo list")]


def item_list(vm):
    return [unquote(dict(x.split("=", 1) for x in line.split()[1:]))
            for line in answer(vm, "holo items")]


def holo_card(tmp_path, tapes, loose=None, name="sd.img", folder=True):
    """A card with tape folders ({"PROCS": {"A.HTP": bytes}}) and loose items."""
    files = {"/UOS/UOS.CFG": b"[system]\nname = TEST TERMINAL\n"}
    if folder:
        files["/UOS/HOLO/"] = b""
    for t, items in tapes.items():
        files[f"/UOS/HOLO/{t}/"] = b""
        files.update({f"/UOS/HOLO/{t}/{n}": d for n, d in items.items()})
    files.update({"/UOS/HOLO/" + n: d for n, d in (loose or {}).items()})
    return card(tmp_path, files, name=name)


def open_reader(vm, n=1):
    answer(vm, "holo open")
    scan = wait_marker(vm, "holo op=scan", n)
    holo_state(vm)
    return scan


def damaged(data):
    bad = bytearray(data)
    bad[-1] ^= 0x55
    return bytes(bad)


def test_three_shipped_tapes(board, uos_image, need_mtools, tmp_path):
    """The shipped card: three tape folders with their titles; each lists its four
    items, each item opens in the pager and BACK returns to the list."""
    with alone(uos_image, board, card(tmp_path, card_tree())) as vm:
        wait_ready(vm)
        scan = open_reader(vm)
        assert (scan["result"], scan["total"], scan["kept"], scan["damaged"]) == \
            ("list", "3", "3", "0"), scan
        marks = [m for m in events(vm, "holo") if m.get("op") == "tape"]
        assert [(m["file"], m["kind"], m["label"]) for m in marks] == \
            [(n, "folder", "ok") for n in NAMES], marks
        tapes = tape_list(vm)
        assert [t["file"] for t in tapes] == list(NAMES)
        assert {t["file"]: t["title"] for t in tapes} == TITLES
        rows = dump_until(vm, lambda r: r[0] == "UOS HOLOTAPE READER" and "> PROCS" in r[3])
        check_golden(rows, "holo_tapes")
        loads = 0
        for i, t in enumerate(NAMES):
            answer(vm, f"holo pick {i}")
            items = wait_marker(vm, "holo op=items", i + 1)
            assert (items["tape"], items["result"], items["total"], items["shown"],
                    items["left"]) == (t, "list", "5", "4", "0"), items
            st = holo_state(vm)
            assert st["screen"] == "entries", st
            listed = item_list(vm)
            assert [(x["file"], x["title"]) for x in listed] == \
                [(n, title) for n, title, _ in ORDER[t][1]], listed
            for e, (name, _, size) in enumerate(ORDER[t][1]):
                answer(vm, f"holo pick {e}")
                loads += 1
                load = wait_marker(vm, "holo op=load", loads)
                assert (load["file"], load["result"]) == (f"{t}/{name}", "ok"), load
                assert int(load["bytes"]) == len(SHIPPED[t][name])
                show = wait_marker(vm, "holo op=show", loads)
                assert (show["tape"], show["entry"], show["bytes"], show["rc"]) == \
                    (t, str(e + 1), str(size), "0"), show
                assert holo_state(vm)["state"] == "reading"
                if i == 0 and e == 0:
                    rows = dump_until(vm, lambda r: "line 1 to" in r[-1])
                    check_golden(rows, "holo_entry")
                key(vm, "back")                 # leaves the pager
                wait_marker(vm, "holo op=close", loads)
                deadline = time.monotonic() + TIMEOUT
                while holo_state(vm)["state"] != "list":
                    assert time.monotonic() < deadline
                    time.sleep(0.05)
                assert holo_state(vm)["screen"] == "entries"
            key(vm, "back")                     # the entry list goes back to the tapes
            assert holo_state(vm)["screen"] == "tapes"
        key(vm, "back")
        wait_marker(vm, "holo op=exit", 1)
        assert holo_state(vm)["state"] == "closed"


def test_damaged_item(board, uos_image, need_mtools, tmp_path):
    """An item with a changed byte shows as damaged with the reason and ENTER on it
    opens nothing; the other items still open."""
    story = dict(SHIPPED["STORY"])
    first = ORDER["STORY"][1][0][0]
    story[first] = damaged(story[first])
    with alone(uos_image, board, holo_card(tmp_path, {"STORY": story})) as vm:
        wait_ready(vm)
        scan = open_reader(vm)
        assert (scan["result"], scan["damaged"]) == ("list", "0"), scan
        answer(vm, "holo pick 0")
        items = wait_marker(vm, "holo op=items", 1)
        assert (items["shown"], items["damaged"]) == ("4", "1"), items
        marks = {m["file"]: m["result"] for m in events(vm, "holo") if m.get("op") == "item"}
        assert marks[first] == "crc", marks
        assert item_list(vm)[0]["err"] == "crc"
        dump_until(vm, lambda r: r[3] == "> 01  DAMAGED: item is damaged")
        answer(vm, "holo pick 0")
        m = wait_marker(vm, "holo op=load", 1)
        assert (m["file"], m["result"]) == (f"STORY/{first}", "refused"), m
        dump_until(vm, lambda r: r[28] == "** THIS HOLOTAPE IS DAMAGED AND CANNOT BE READ.")
        assert holo_state(vm)["screen"] == "entries"
        answer(vm, "holo pick 1")
        assert wait_marker(vm, "holo op=load", 2)["result"] == "ok"


def test_damaged_label(board, uos_image, need_mtools, tmp_path):
    """A tape whose label is damaged shows its folder name and a note, and still
    opens: its items come in name order."""
    story = dict(SHIPPED["STORY"])
    story["TAPE.HTP"] = damaged(story["TAPE.HTP"])
    with alone(uos_image, board, holo_card(tmp_path, {"STORY": story})) as vm:
        wait_ready(vm)
        open_reader(vm)
        tape = wait_marker(vm, "holo op=tape", 1)
        assert (tape["kind"], tape["label"]) == ("folder", "damaged"), tape
        assert tape_list(vm)[0]["label"] == "damaged"
        dump_until(vm, lambda r: r[3] == "> STORY        STORY  (LABEL DAMAGED)")
        answer(vm, "holo pick 0")
        items = wait_marker(vm, "holo op=items", 1)
        assert (items["shown"], items["damaged"]) == ("4", "0"), items
        assert [x["file"] for x in item_list(vm)] == \
            sorted(n for n in SHIPPED["STORY"] if n != "TAPE.HTP")
        dump_until(vm, lambda r: r[1] == "Tape: STORY")


def test_text_item_named_tape(board, uos_image, need_mtools, tmp_path):
    """A TAPE.HTP of kind 4 is no label: the tape has none, its row shows the
    folder name with no note, and the entry list shows the file as a text item."""
    tape = {"A.HTP": text_item("Day one", b"one"), "TAPE.HTP": text_item("Not a label", b"x")}
    with alone(uos_image, board, holo_card(tmp_path, {"JOURNAL": tape})) as vm:
        wait_ready(vm)
        open_reader(vm)
        mark = wait_marker(vm, "holo op=tape", 1)
        assert (mark["kind"], mark["label"]) == ("folder", "none"), mark
        t = tape_list(vm)[0]
        assert (t["label"], t["title"]) == ("none", "-"), t     # "-": no title
        rows = dump_until(vm, lambda r: r[3].startswith("> JOURNAL"))
        assert "DAMAGED" not in rows[3], rows[3]
        answer(vm, "holo pick 0")
        items = wait_marker(vm, "holo op=items", 1)
        assert (items["shown"], items["damaged"]) == ("2", "0"), items
        assert [(x["file"], x["title"]) for x in item_list(vm)] == \
            [("A.HTP", "Day one"), ("TAPE.HTP", "Not a label")]


def later_kind(data, kind):
    """A valid item with its kind changed to one this terminal has no slot for."""
    out = bytearray(data)
    out[RIMG.HDR_OFFSET + 0x28:RIMG.HDR_OFFSET + 0x2C] = kind.to_bytes(4, "little")
    out[RIMG.CRC_OFFSET:RIMG.CRC_OFFSET + 4] = b"\0\0\0\0"
    out[RIMG.CRC_OFFSET:RIMG.CRC_OFFSET + 4] = \
        RIMG.image_crc(bytes(out), len(out)).to_bytes(4, "little")
    return bytes(out)


def test_item_of_a_later_kind(board, uos_image, need_mtools, tmp_path):
    """An item of kind 9, a kind a later version may add, lists as not for this
    terminal: steps 1 to 3 give its kind, it is not damaged."""
    tape = {"A.HTP": text_item("Day one", b"one"),
            "B.HTP": later_kind(text_item("Later", b"later"), 9)}
    with alone(uos_image, board, holo_card(tmp_path, {"JOURNAL": tape})) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo pick 0")
        items = wait_marker(vm, "holo op=items", 1)
        assert (items["shown"], items["other"], items["damaged"]) == ("2", "1", "0"), items
        assert [(x["file"], x["kind"]) for x in item_list(vm)] == \
            [("A.HTP", "4"), ("B.HTP", "9")]
        dump_until(vm, lambda r: r[4] == "  02  NOT FOR THIS TERMINAL")


def test_loose_item_and_a_bad_folder(board, uos_image, need_mtools, tmp_path):
    """A loose item beside the folders is a tape of one item: ENTER reads it at once
    and BACK returns to the tape list. A folder of a bad name does not show. An item
    of another kind is not for this terminal."""
    procs = dict(SHIPPED["PROCS"])
    procs["SONG.HTP"] = RIMG.data_item(b"\x80" * 8000, 3, name="SONG", title="A song")
    tapes = {"PROCS": procs, "A$B": {"X.HTP": text_item("Hidden", b"hidden")}}
    loose = {"NOTE.HTP": text_item("A note", b"Read me.\n"),
             "PROCS.HTP": text_item("Loose procs", b"x")}
    with alone(uos_image, board, holo_card(tmp_path, tapes, loose)) as vm:
        wait_ready(vm)
        scan = open_reader(vm)
        assert (scan["total"], scan["kept"]) == ("3", "3"), scan
        assert [(t["file"], t["kind"]) for t in tape_list(vm)] == \
            [("NOTE.HTP", "item"), ("PROCS", "folder"), ("PROCS.HTP", "item")]
        dump_until(vm, lambda r: r[3] == "> NOTE.HTP     A note")
        answer(vm, "holo pick 0")
        load = wait_marker(vm, "holo op=load", 1)
        assert (load["file"], load["result"]) == ("NOTE.HTP", "ok"), load
        show = wait_marker(vm, "holo op=show", 1)
        assert (show["tape"], show["entry"], show["bytes"]) == ("NOTE.HTP", "0", "9"), show
        assert holo_state(vm)["state"] == "reading"
        key(vm, "back")
        wait_marker(vm, "holo op=close", 1)
        deadline = time.monotonic() + TIMEOUT
        while holo_state(vm)["state"] != "list":
            assert time.monotonic() < deadline
            time.sleep(0.05)
        st = holo_state(vm)
        assert (st["screen"], st["sel"]) == ("tapes", "0"), st
        # The song in PROCS is listed but not for this terminal.
        answer(vm, "holo pick 1")
        items = wait_marker(vm, "holo op=items", 1)
        assert (items["shown"], items["other"]) == ("5", "1"), items
        song = [i for i, x in enumerate(item_list(vm)) if x["file"] == "SONG.HTP"][0]
        assert item_list(vm)[song]["kind"] == "3"
        dump_until(vm, lambda r: r[3 + song] == f"  {song + 1:02d}  NOT FOR THIS TERMINAL")
        answer(vm, f"holo pick {song}")
        m = wait_marker(vm, "holo op=load", 2)
        assert (m["file"], m["result"]) == ("PROCS/SONG.HTP", "foreign"), m
        dump_until(vm, lambda r: r[28] == "** THIS ITEM IS NOT FOR THIS TERMINAL.")


def test_two_picks_in_one_write(board, uos_image, need_mtools, tmp_path):
    """Two picks in one port write each act on their own index: the first one on the
    damaged item is refused, the second one lists its tape."""
    loose = {"BAD.HTP": damaged(text_item("Bad", b"bad"))}
    with alone(uos_image, board, holo_card(tmp_path, SHIPPED, loose)) as vm:
        wait_ready(vm)
        open_reader(vm)
        replies = batch(vm, ["holo pick 0", "holo pick 1"])
        assert [r[0] for r in replies] == ["ok", "ok"], replies
        wait_marker(vm, "holo op=items", 1)
        loads = [(m["file"], m["result"]) for m in events(vm, "holo") if m.get("op") == "load"]
        assert loads == [("BAD.HTP", "refused")], loads
        assert wait_marker(vm, "holo op=items", 1)["tape"] == "PROCS"
        assert holo_state(vm)["screen"] == "entries"


def test_pick_after_the_reader_closed(board, uos_image, need_mtools, tmp_path):
    """A pick that reaches the loop after its reader closed and a new one opened does
    nothing in the new reader."""
    with alone(uos_image, board, holo_card(tmp_path, SHIPPED)) as vm:
        wait_ready(vm)
        open_reader(vm)
        replies = batch(vm, [FILLER, "key back", "holo pick 1"])
        assert [r[0] for r in replies] == ["ok", "ok", "ok"], replies
        wait_marker(vm, "holo op=exit", 1)
        vm.wait_for(re.compile(r"@RC stage=uos ev=holo result=\w+\r?\n"), timeout=TIMEOUT)
        res = [m["result"] for m in events(vm, "holo") if "op" not in m]
        assert res == ["gone"], res
        open_reader(vm, 2)
        st = holo_state(vm)
        assert (st["screen"], st["open"]) == ("tapes", "none"), st
        assert not [m for m in events(vm, "holo") if m.get("op") in ("load", "items")]


def test_pick_then_back_in_one_write(board, uos_image, need_mtools, tmp_path):
    """A pick, then BACK, in one write: the pick runs first, on the open reader, and
    BACK then closes it. The pick lands on a damaged item, which is refused at once."""
    loose = {"BAD.HTP": damaged(text_item("Bad", b"bad"))}
    with alone(uos_image, board, holo_card(tmp_path, SHIPPED, loose)) as vm:
        wait_ready(vm)
        open_reader(vm)
        replies = batch(vm, ["holo pick 0", "key back"])
        assert [r[0] for r in replies] == ["ok", "ok"], replies
        wait_marker(vm, "holo op=exit", 1)
        assert holo_state(vm)["state"] == "closed"
        load = [(m["file"], m["result"]) for m in events(vm, "holo") if m.get("op") == "load"]
        assert load == [("BAD.HTP", "refused")], load
        assert not [m for m in events(vm, "holo") if m.get("result") == "gone"]


def test_back_during_a_listing(board, uos_image, need_mtools, tmp_path):
    """BACK while a tape of 40 items lists returns to the tape list, and the listing
    stops."""
    items = {f"E{i:02d}.HTP": text_item(f"Entry {i}", b"x") for i in range(40)}
    with alone(uos_image, board, holo_card(tmp_path, {"BIG": items})) as vm:
        wait_ready(vm)
        open_reader(vm)
        replies = batch(vm, ["holo pick 0", "key back"])
        assert [r[0] for r in replies] == ["ok", "ok"], replies
        m = wait_marker(vm, "holo op=items", 1)
        assert m["result"] == "back" and int(m["total"]) < 40, m
        st = holo_state(vm)
        assert (st["state"], st["screen"]) == ("list", "tapes"), st
        n = len([x for x in events(vm, "holo") if x.get("op") == "item"])
        time.sleep(0.3)
        assert len([x for x in events(vm, "holo") if x.get("op") == "item"]) == n


def test_damaged_after_the_scan(board, hooks_image, need_mtools, tmp_path):
    """A loose item that was good at the scan and is damaged when opened: the load
    marks it damaged in the list. The file system's test command rewrites it."""
    loose = {"NOTE.HTP": text_item("A note", b"Read me.\n")}
    with alone(hooks_image, board, holo_card(tmp_path, {}, loose)) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "fs write SYS$HOLO:NOTE.HTP broken")
        wait_marker(vm, "fs op=write", 1)
        answer(vm, "holo pick 0")
        m = wait_marker(vm, "holo op=load", 1)
        assert (m["result"], m["why"]) == ("damaged", "short"), m
        assert tape_list(vm)[0]["err"] == "short"
        dump_until(vm, lambda r: "DAMAGED: " in r[3])


def test_no_tapes_no_folder_no_card(board, uos_image, need_mtools, tmp_path):
    """An empty HOLO folder, no HOLO folder, no /UOS tree and no card: each shows its
    own line and BACK leaves. An empty tape folder holds no text."""
    cases = [("empty", holo_card(tmp_path, {}, name="a.img"),
              "  No holotapes found in SYS$HOLO."),
             ("nofolder", holo_card(tmp_path, {}, name="b.img", folder=False),
              "  This card has no holotape folder, SYS$HOLO."),
             ("nofolder", card(tmp_path, {"/ROBCO/README.TXT": b"x\n"}, name="c.img"),
              "  This card has no holotape folder, SYS$HOLO."),
             ("nocard", None, "  No card. Insert a UOS card to read holotapes.")]
    for want, sd, line in cases:
        with alone(uos_image, board, sd) as vm:
            wait_ready(vm)
            scan = open_reader(vm)
            assert (scan["result"], scan["kept"]) == (want, "0"), (want, scan)
            dump_until(vm, lambda r: r[3] == line)
            key(vm, "select")                   # nothing to open
            key(vm, "back")
            wait_marker(vm, "holo op=exit", 1)
            assert not [m for m in events(vm, "holo") if m.get("op") in ("load", "show")]
    with alone(uos_image, board, holo_card(tmp_path, {"EMPTY": {}}, name="d.img")) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo pick 0")
        m = wait_marker(vm, "holo op=items", 1)
        assert (m["result"], m["shown"]) == ("empty", "0"), m
        dump_until(vm, lambda r: r[3] == "  This tape holds no text.")


def test_more_tapes_than_a_screen(board, uos_image, need_mtools, tmp_path):
    """40 tapes: the list keeps 32 and says so, the window scrolls to keep the
    selection in view, and the last kept tape opens."""
    item = text_item("Small", b"small\n")
    loose = {f"T{i:02d}.HTP": item for i in range(40)}
    with alone(uos_image, board, holo_card(tmp_path, {}, loose)) as vm:
        wait_ready(vm)
        scan = open_reader(vm)
        assert (scan["total"], scan["kept"]) == ("40", "32"), scan
        dump_until(vm, lambda r: r[1] == "Holotapes in SYS$HOLO: 40, first 32 shown")
        answer(vm, "holo pick 31")
        load = wait_marker(vm, "holo op=load", 1)
        assert (load["file"], load["result"]) == ("T31.HTP", "ok"), load
        wait_marker(vm, "holo op=show", 1)
        key(vm, "back")
        rows = dump_until(vm, lambda r: any(x.startswith("> T31.HTP") for x in r))
        assert rows.index(next(x for x in rows if x.startswith("> T31.HTP"))) <= 27
        assert not any(x.startswith("  T00.HTP") for x in rows), rows
        # UP from the first wraps to the last.
        answer(vm, "holo pick 0")
        wait_marker(vm, "holo op=show", 2)
        key(vm, "back")
        wait_marker(vm, "holo op=close", 2)
        holo_state(vm)
        key(vm, "up")
        st = holo_state(vm)
        assert st["sel"] == "31", st


def test_32_and_40_items(board, uos_image, need_mtools, tmp_path):
    """A tape of 32 items lists them all and scrolls; one of 40 lists 32 and leaves
    8 out."""
    items = {f"E{i:02d}.HTP": text_item(f"Entry {i}", b"x") for i in range(40)}
    full = dict(list(items.items())[:32])
    with alone(uos_image, board, holo_card(tmp_path, {"A": full, "B": items})) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo pick 0")
        m = wait_marker(vm, "holo op=items", 1)
        assert (m["total"], m["shown"], m["left"]) == ("32", "32", "0"), m
        key(vm, "up")
        rows = dump_until(vm, lambda r: r[27] == "> 32  Entry 31")
        assert rows[3] == "  08  Entry 7", rows
        key(vm, "back")
        answer(vm, "holo pick 1")
        m = wait_marker(vm, "holo op=items", 2)
        assert (m["total"], m["shown"], m["left"]) == ("40", "32", "8"), m
        assert [x["file"] for x in item_list(vm)] == sorted(items)[:32]


def big_item():
    """The largest text item: 32768 bytes of text."""
    body = (b"THE PUMP HUMS. THE GAUGE HOLDS. " * 1024)[:RIMG.TEXT_MAX]
    return text_item("Station log, full reel", body[:-1] + b"\n", name="BIG")


def test_largest_item_load_time(board, uos_image, need_mtools, tmp_path):
    """An item of 32768 bytes of text loads in one read call; the marker gives its
    time, printed for the docs. The loading line shows first."""
    data = big_item()
    with alone(uos_image, board, holo_card(tmp_path, {"BIG": {"BIG.HTP": data}})) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo pick 0")
        item = wait_marker(vm, "holo op=item", 1)
        answer(vm, "holo pick 0")
        load = wait_marker(vm, "holo op=load", 1)
        assert (load["result"], int(load["bytes"])) == ("ok", len(data)), load
        print(f"\nholo board={board} bytes={len(data)} list_bytes={item['bytes']} "
              f"load_us={load['us']} load_ticks={load['ticks']}")
        show = wait_marker(vm, "holo op=show", 1)
        assert (show["entry"], show["bytes"], show["rc"]) == ("1", str(RIMG.TEXT_MAX), "0"), show
        key(vm, "back")
        wait_marker(vm, "holo op=close", 1)


def test_no_memory(board, hooks_image, need_mtools, tmp_path):
    """With the heap held by a test command, loading the largest item fails with the
    no-memory line and the item is not marked damaged."""
    with alone(hooks_image, board, holo_card(tmp_path, {}, {"BIG.HTP": big_item()})) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo hog")
        answer(vm, "holo pick 0")
        load = wait_marker(vm, "holo op=load", 1)
        assert load["result"] == "nomem", load
        dump_until(vm, lambda r: r[28] == "** NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.")
        # The result goes out once on the serial line too.
        assert vm.serial.count("NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.") == 1, vm.serial
        assert tape_list(vm)[0]["err"] == "ok"
        answer(vm, "holo hog")                  # gives the heap back
        answer(vm, "holo pick 0")
        assert wait_marker(vm, "holo op=load", 2)["result"] == "ok"


def test_no_memory_during_the_scan(board, hooks_image, need_mtools, tmp_path):
    """With the heap held while the reader scans, the item is shown as not checked,
    never damaged; once the heap is free, picking it opens it."""
    with alone(hooks_image, board, holo_card(tmp_path, {}, {"BIG.HTP": big_item()})) as vm:
        wait_ready(vm)
        answer(vm, "holo hog")
        scan = open_reader(vm)
        assert (scan["damaged"], scan["unchecked"]) == ("0", "1"), scan
        tape = wait_marker(vm, "holo op=tape", 1)
        assert tape["result"] == "unchecked", tape
        assert tape_list(vm)[0]["err"] == "unchecked"
        dump_until(vm, lambda r: r[3] == "> BIG.HTP      NOT CHECKED: select it to try again")
        answer(vm, "holo hog")                  # gives the heap back
        answer(vm, "holo pick 0")
        load = wait_marker(vm, "holo op=load", 1)
        assert load["result"] == "ok", load
        assert holo_state(vm)["state"] == "reading"
        assert tape_list(vm)[0]["err"] == "ok"


def test_reader_with_a_session(board, hooks_image, need_mtools, tmp_path):
    """A logged-in GUEST, no privilege, reads the tapes with its own rights; a second
    `holo open` while the reader is open is refused."""
    with alone(hooks_image, board, card(tmp_path, card_tree())) as vm:
        wait_ready(vm)
        wait_marker(vm, "login state=user", 1)
        answer(vm, "sess login GUEST")
        wait_marker(vm, "session screen=shell", 1)
        scan = open_reader(vm)
        assert (scan["result"], scan["kept"]) == ("list", "3"), scan
        answer(vm, "holo open")
        wait_marker(vm, "holo result=busy", 1)
        answer(vm, "holo pick 2")
        assert wait_marker(vm, "holo op=items", 1)["shown"] == "4"
        answer(vm, "holo pick 0")
        assert wait_marker(vm, "holo op=load", 1)["result"] == "ok"
        key(vm, "back")
        key(vm, "back")
        key(vm, "back")
        wait_marker(vm, "holo op=exit", 1)
        rows = dump_until(vm, lambda r: any("command shell" in x for x in r))
        assert rows


def test_no_items_during_a_new_scan(board, hooks_image, need_mtools, tmp_path):
    """A logout while an entry list shows closes the reader. During the scan of the
    next reader, `holo list` and `holo items` print nothing of the reader before."""
    item = text_item("Small", b"small\n")
    extra = {f"/UOS/HOLO/T{i:02d}/A.HTP": item for i in range(28)}
    with alone(hooks_image, board, card(tmp_path, card_tree(extra))) as vm:
        wait_ready(vm)
        wait_marker(vm, "login state=user", 1)
        answer(vm, "sess login GUEST")
        wait_marker(vm, "session screen=shell", 1)
        open_reader(vm)
        answer(vm, "holo pick 0")
        wait_marker(vm, "holo op=items", 1)
        assert item_list(vm)
        answer(vm, "sess logout")
        wait_marker(vm, "holo op=exit", 1)
        wait_marker(vm, "login state=user", 2)
        answer(vm, "sess login GUEST")
        wait_marker(vm, "session screen=shell", 2)
        answer(vm, "holo open")
        seen = 0
        deadline = time.monotonic() + TIMEOUT
        while time.monotonic() < deadline and \
                len([m for m in events(vm, "holo") if m.get("op") == "scan"]) < 2:
            # The scan can end between two commands of one batch. Only a batch
            # that the scan covers whole counts: the state is asked before and
            # after the two commands under test.
            replies = batch(vm, ["holo state", "holo list", "holo items", "holo state"])
            if all("state=scan" in replies[i][1][0].split() for i in (0, 3)):
                seen += 1
                assert replies[1][1] == [] and replies[2][1] == [], replies
        assert seen, "the scan ended before a command saw it"


def hold(vm, name, repeats):
    """A held key through the test-only `hold` command: a press, repeats, a release."""
    answer(vm, f"hold {name} {repeats}")


def test_held_back_does_one_step(board, hooks_image, need_mtools, tmp_path):
    """A held BACK or LEFT goes back one step: the pager to the entry list, the
    entry list to the tape list. It never leaves the reader."""
    with alone(hooks_image, board, holo_card(tmp_path, SHIPPED)) as vm:
        wait_ready(vm)
        open_reader(vm)
        answer(vm, "holo pick 0")
        wait_marker(vm, "holo op=items", 1)
        answer(vm, "holo pick 0")
        wait_marker(vm, "holo op=show", 1)
        assert holo_state(vm)["state"] == "reading"
        hold(vm, "back", 3)
        st = holo_state(vm)
        assert (st["state"], st["screen"]) == ("list", "entries"), st
        hold(vm, "left", 3)
        st = holo_state(vm)
        assert (st["state"], st["screen"]) == ("list", "tapes"), st
        assert not [m for m in events(vm, "holo") if m.get("op") == "exit"]


def test_held_select_loads_once(board, hooks_image, need_mtools, tmp_path):
    """A held SELECT or RIGHT on a tape acts once. A damaged item is refused once, a
    tape folder lists once and its entry list stays up."""
    loose = {"BAD.HTP": damaged(text_item("Bad", b"bad"))}
    with alone(hooks_image, board, holo_card(tmp_path, SHIPPED, loose)) as vm:
        wait_ready(vm)
        open_reader(vm)
        hold(vm, "select", 3)
        holo_state(vm)
        hold(vm, "right", 3)
        holo_state(vm)
        loads = [(m["file"], m["result"]) for m in events(vm, "holo") if m.get("op") == "load"]
        assert loads == [("BAD.HTP", "refused")] * 2, loads
        key(vm, "down")
        hold(vm, "select", 3)
        wait_marker(vm, "holo op=items", 1)
        st = holo_state(vm)
        assert (st["state"], st["screen"]) == ("list", "entries"), st
        assert len([m for m in events(vm, "holo") if m.get("op") == "items"]) == 1
        assert not [m for m in events(vm, "holo") if m.get("op") == "show"]


def test_held_down_moves_rows(board, hooks_image, need_mtools, tmp_path):
    """A held DOWN moves one row per press and per repeat, and a held UP moves back."""
    with alone(hooks_image, board, holo_card(tmp_path, SHIPPED)) as vm:
        wait_ready(vm)
        open_reader(vm)
        hold(vm, "down", 1)
        assert holo_state(vm)["sel"] == "2"
        hold(vm, "up", 1)
        assert holo_state(vm)["sel"] == "0"


def test_pick_under_another_screen_is_refused(board, uos_image, need_mtools, tmp_path):
    """A reader covered by another screen takes no pick. `holo pick` says
    "covered", lists nothing and pushes nothing over the screen on top."""
    from uos import state as sys_state
    with alone(uos_image, board, card(tmp_path, card_tree())) as vm:
        wait_ready(vm)
        open_reader(vm)
        before = holo_state(vm)
        answer(vm, "page short")
        wait_marker(vm, "page top=0", 1)
        assert sys_state(vm)["screen"] == "pager"
        answer(vm, "holo pick 1")
        assert holo_state(vm) == before
        assert sys_state(vm)["screen"] == "pager"
        assert not [m for m in events(vm, "holo") if m.get("op") == "items"]
        wait_marker(vm, "holo result=covered", 1)
        key(vm, "back")
        wait_marker(vm, "page result=done", 1)
        assert sys_state(vm)["screen"] == "holo"
        answer(vm, "holo pick 1")
        assert wait_marker(vm, "holo op=items", 1)["result"] == "list"
