"""The two knobs: `[input] knobs`, the `knobs` boot step, the `knob`
markers of the levels service and the store in /UOS/UOS.SET.

QEMU models no contact and no pull-up, so no test here reads an encoder:
every turn is a `dial` line of the script port. Guest time passes with a
`wait` line, so no check reads the host clock.
"""

import pytest

from test_dev import CFG as DEV_CFG
from test_dev import dev_list
from test_dev import wait_ready as wait_dev
from test_levels import NORMAL, colours, green_at, settled_shot
from test_shell import card_get
from test_sound import check_ramp, key_lines, login_card
from uos import (alone, answer, batch, card_names, events, one, order, uos_card, wait_marker,
                 wait_ready)

KNOBS_CFG = b"[system]\nname = TEST TERMINAL\n[input]\nknobs = on\n"
SET = "/UOS/UOS.SET"
LEVELS_CFG = (b"[system]\nname = TEST TERMINAL\nbrightness = 50\n[input]\nknobs = on\n"
              b"[audio]\nvolume = 30\n")


def knob_marks(vm, what=None):
    return [m for m in events(vm, "knob") if "what" in m and (what is None or m["what"] == what)]


def store_marks(vm):
    return [m for m in events(vm, "knob") if "store" in m]


def turn(vm, dial, steps):
    """One `dial` line; waits for the next `knob what=` marker of that knob."""
    what = ("volume", "brightness")[dial]
    n = len(knob_marks(vm, what))
    answer(vm, f"dial {dial} {steps}")
    return wait_marker(vm, f"knob what={what}", n + 1)


def level(vm):
    lines = answer(vm, "level")
    assert len(lines) == 1 and lines[0].startswith("level "), lines
    return dict(f.split("=", 1) for f in lines[0].split()[1:])


def quiet(vm, ms):
    """Guest time passes: a `wait` line, then a `state` line."""
    return batch(vm, [f"wait {ms}", "state"])


def store_text(volume, brightness):
    return f"[knobs]\nvolume = {volume}\nbrightness = {brightness}\n".encode()


def test_knobs_are_off_by_default(board, uos_image, need_mtools, tmp_path):
    sd = uos_card(tmp_path)
    with alone(uos_image, board, sd) as vm:
        wait_ready(vm)
        k = one(vm, "knobs")
        assert (k["result"], k["rc"], k["setting"]) == ("off", "0", "0"), k
        evs = order(vm)
        assert evs.index("buttons") < evs.index("knobs") < evs.index("rtc"), evs
        assert one(vm, "config")["knobs"] == "0"
        lv = one(vm, "levels")
        assert (lv["knobs"], lv["store"]) == ("0", "off"), lv
        assert answer(vm, "dial 0 -3") == []
        quiet(vm, 300)
        assert not events(vm, "knob"), vm.serial
        assert level(vm)["volume"] == "80"
        answer(vm, "level volume 40")
        quiet(vm, 3500)
        assert not events(vm, "knob"), vm.serial
    assert "UOS.SET" not in card_names(sd, "UOS")


def test_knobs_on_starts_the_dials(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path, KNOBS_CFG)) as vm:
        wait_ready(vm)
        k = one(vm, "knobs")
        assert (k["result"], k["rc"], k["setting"], k["gpio"]) == \
            ("on", "0", "1", "disabled_stuck"), k
        b = one(vm, "buttons")
        assert (b["result"], b["rc"], b["setting"], b["repeat"]) == \
            ("disabled_stuck", "0", "1", "none"), b
        assert one(vm, "config")["knobs"] == "1"
        lv = one(vm, "levels")
        assert (lv["volume"], lv["brightness"], lv["knobs"], lv["store"]) == \
            ("80", "100", "1", "missing"), lv
        st = dict(f.split("=", 1) for f in answer(vm, "state")[0].split())
        assert st["error"] == "none", st


def test_knobs_with_the_buttons_off(board, uos_image, need_mtools, tmp_path):
    cfg = b"[system]\nname = TEST TERMINAL\n[input]\nbuttons = off\nknobs = on\n"
    with alone(uos_image, board, uos_card(tmp_path, cfg)) as vm:
        wait_ready(vm)
        assert one(vm, "buttons")["result"] == "off"
        k = one(vm, "knobs")
        assert (k["result"], k["gpio"]) == ("on", "active"), k
        m = turn(vm, 0, -1)
        assert (m["steps"], m["value"]) == ("-1", "75"), m


def test_the_volume_knob_steps_and_stops(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path, KNOBS_CFG)) as vm:
        wait_ready(vm)
        m = turn(vm, 0, -3)
        assert (m["steps"], m["value"]) == ("-3", "65"), m
        assert turn(vm, 0, 10)["value"] == "100"
        m = turn(vm, 0, 3)
        assert (m["steps"], m["value"]) == ("3", "100"), m
        assert turn(vm, 0, -30)["value"] == "0"
        assert turn(vm, 0, -1)["value"] == "0"
        assert level(vm)["volume"] == "0"


def test_the_brightness_knob_dims_and_stops_at_20(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path, KNOBS_CFG)) as vm:
        wait_ready(vm)
        assert turn(vm, 1, -4)["value"] == "80"
        at80 = green_at(80)
        assert at80[NORMAL] == (41, 179, 82), at80
        got = colours(settled_shot(vm, tmp_path, "b80"))
        assert got <= set(at80), got
        assert turn(vm, 1, -20)["value"] == "20"
        assert turn(vm, 1, -1)["value"] == "20"
        at20 = green_at(20)
        assert at20[NORMAL] == (10, 45, 20), at20
        got = colours(settled_shot(vm, tmp_path, "b20"))
        assert got <= set(at20), got
        assert level(vm)["brightness"] == "20"


def test_a_volume_turn_clicks_at_the_new_level(board, uos_image, need_mtools, tmp_path):
    cfg = KNOBS_CFG + b"[audio]\nsound = on\nvolume = 80\ntrace = on\n"
    with alone(uos_image, board, login_card(tmp_path, cfg)) as vm:
        wait_ready(vm)
        check_ramp(vm)
        n = len(key_lines(vm))
        turn(vm, 0, -4)
        quiet(vm, 300)
        plays = key_lines(vm)[n:]
        assert len(plays) == 1 and plays[0]["vol"] == "60", plays
        assert turn(vm, 0, -20)["value"] == "0"
        quiet(vm, 300)
        n = len(key_lines(vm))
        assert turn(vm, 0, -1)["value"] == "0"
        quiet(vm, 300)
        assert len(key_lines(vm)) == n, key_lines(vm)[n:]


def test_a_turn_is_not_a_key(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path, KNOBS_CFG)) as vm:
        wait_ready(vm)
        turn(vm, 0, 1)
        turn(vm, 1, -1)
        quiet(vm, 300)
        assert not events(vm, "key"), vm.serial


def test_the_levels_are_stored_after_three_quiet_seconds(board, uos_image, need_mtools, tmp_path):
    sd = uos_card(tmp_path, KNOBS_CFG)
    with alone(uos_image, board, sd) as vm:
        wait_ready(vm)
        turn(vm, 0, -2)
        quiet(vm, 1500)
        turn(vm, 1, -1)
        # Two seconds after the last change, more than three after the first.
        quiet(vm, 2000)
        assert not store_marks(vm), vm.serial
        m = wait_marker(vm, "knob store=ok")
        assert (m["volume"], m["brightness"]) == ("70", "95"), m
        assert int(m["after_ms"]) >= 3000, m
        quiet(vm, 3500)
        assert len(store_marks(vm)) == 1, store_marks(vm)
    assert card_get(sd, "UOS/UOS.SET", tmp_path) == store_text(70, 95)
    names = card_names(sd, "UOS")
    assert not [n for n in names if n[0] in "~#"], names


def test_a_level_turned_back_is_not_stored(board, uos_image, need_mtools, tmp_path):
    sd = uos_card(tmp_path, KNOBS_CFG, extra={SET: store_text(80, 100)})
    with alone(uos_image, board, sd) as vm:
        wait_ready(vm)
        assert one(vm, "levels")["store"] == "loaded"
        turn(vm, 0, -1)
        turn(vm, 0, 1)
        quiet(vm, 3500)
        assert not store_marks(vm), vm.serial


def test_a_restart_comes_up_at_the_stored_levels(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path, KNOBS_CFG)) as vm:
        wait_ready(vm)
        turn(vm, 0, -6)
        turn(vm, 1, -8)
        m = wait_marker(vm, "knob store=ok")
        assert (m["volume"], m["brightness"]) == ("50", "60"), m
        vm.send("reboot\n", port=1)
        wait_marker(vm, "ready", 2)
        lv = events(vm, "levels")
        assert len(lv) == 2, lv
        assert (lv[1]["volume"], lv[1]["brightness"], lv[1]["store"]) == ("50", "60", "loaded"), lv
        assert events(vm, "config")[1]["volume"] == "80"
        assert level(vm) == {"volume": "50", "brightness": "60"}
        got = colours(settled_shot(vm, tmp_path, "b60"))
        assert got <= set(green_at(60)), got
        quiet(vm, 3500)
        assert len(store_marks(vm)) == 1, store_marks(vm)


def test_a_stored_level_wins_over_the_settings(board, uos_image, need_mtools, tmp_path):
    sd = uos_card(tmp_path, LEVELS_CFG, extra={SET: store_text(70, 90)})
    with alone(uos_image, board, sd) as vm:
        wait_ready(vm)
        c = one(vm, "config")
        assert (c["volume"], c["brightness"]) == ("30", "50"), c
        lv = one(vm, "levels")
        assert (lv["volume"], lv["brightness"], lv["store"]) == ("70", "90", "loaded"), lv


@pytest.mark.parametrize("text", [
    b"[knobs]\nvolume = 300\nbrightness = 100\n",
    b"[knobs]\nvolume = 70\n",
    b"[knobs\nvolume = 70\nbrightness = 90\n",
], ids=["range", "missing", "syntax"])
def test_a_bad_store_is_ignored(board, uos_image, need_mtools, tmp_path, text):
    sd = uos_card(tmp_path, LEVELS_CFG, extra={SET: text})
    with alone(uos_image, board, sd) as vm:
        wait_ready(vm)
        lv = one(vm, "levels")
        assert (lv["volume"], lv["brightness"], lv["store"]) == ("30", "50", "bad"), lv
        st = dict(f.split("=", 1) for f in answer(vm, "state")[0].split())
        assert st["error"] == "none", st
        turn(vm, 0, 1)
        m = wait_marker(vm, "knob store=ok")
        assert (m["volume"], m["brightness"]) == ("35", "50"), m
        assert int(m["after_ms"]) >= 3000, m
    assert card_get(sd, "UOS/UOS.SET", tmp_path) == store_text(35, 50)


@pytest.mark.parametrize("knobs", ["on", "off"])
def test_the_knob_pins_are_refused_for_devices(board, uos_image, need_mtools, tmp_path, knobs):
    devs = b"".join(b"[device P%d]\ntype = light\ngpio = %d\n" % (p, p) for p in (16, 19, 23, 24, 12))
    cfg = b"[system]\nname = TEST TERMINAL\n[input]\nknobs = " + knobs.encode() + b"\n"
    sd = uos_card(tmp_path, cfg=cfg, extra={DEV_CFG: devs})
    with alone(uos_image, board, sd) as vm:
        wait_dev(vm)
        errs = [(m["name"], m["why"]) for m in events(vm, "deverr")]
        if knobs == "on":
            assert errs == [(f"P{p}", "PINUSED") for p in (16, 19, 23, 24)], errs
            assert list(dev_list(vm)) == ["P12"]
        else:
            assert errs == [], errs
            assert sorted(dev_list(vm)) == sorted(f"P{p}" for p in (16, 19, 23, 24, 12))
