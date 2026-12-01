"""The two live levels: `[system] brightness`, the `levels` service and its
`level` command.

The console scales each channel of the four scheme colours as
(c * percent + 50) / 100, so at 100 no pixel changes. The goldens are text
and hold no pixel: the tests here read pixel values from screenshots.

A `level` line that changes the screen marks it for a draw in the loop's
next pass. The port can answer more lines before that pass: the loop's idle
wait reads the port for up to one tick and answers each line it gets. So a
screenshot first holds the port for 50 ms of guest time with `wait`. The
idle wait that read the `level` line ends within two ticks, 20 ms, so the
`state` line after `wait` is read in a later pass, after the draw. Guest
time does not depend on the speed of the host.
"""

import re

from test_menu import login_menu, menu_card
from test_shell import expect, login, out, shell_card
from test_sound import KEY_PCM, ON_CFG, check_ramp, key_lines, login_card, user_prompt
from uos import (IDLE, TIMEOUT, alone, answer, batch, check_golden, dump, one,
                 screenshot, state, uos_card, wait_ready)

# The green scheme of src/gfx/schemes.c in the library: background, dim,
# normal and bright.
GREEN = [(0x0a, 0x1a, 0x0e), (0x1f, 0x8a, 0x3d), (0x33, 0xe0, 0x66), (0xb0, 0xff, 0xc8)]
BG, DIM, NORMAL, BRIGHT = range(4)
AUDIO = re.compile(r"@RC stage=uos ev=audio[ _]")


def scale(rgb, percent):
    """One colour as the console draws it at `percent`."""
    return tuple((c * percent + 50) // 100 for c in rgb)


def green_at(percent):
    return [scale(c, percent) for c in GREEN]


def level(vm, *words):
    """Sends a `level` line; returns its one reply line as a dict."""
    lines = answer(vm, " ".join(("level",) + words))
    assert len(lines) == 1 and lines[0].startswith("level "), lines
    return dict(f.split("=", 1) for f in lines[0].split()[1:])


def status(vm, line):
    return vm.script(line, timeout=TIMEOUT).status


def colours(img):
    """The set of pixel values of a screenshot."""
    return {c for _, c in img.getcolors(maxcolors=1 << 20)}


def settled_shot(vm, tmp_path, name):
    """A screenshot once every draw that a line sent before it asked for ran."""
    (st, _), (ok, _) = batch(vm, ["wait 50", "state"])
    assert st == "ok" and ok == "ok", (st, ok)
    return screenshot(vm, tmp_path, name)


def test_the_default_changes_no_pixel(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        assert one(vm, "config")["brightness"] == "100"
        lv = one(vm, "levels")
        assert (lv["volume"], lv["brightness"]) == ("80", "100"), lv
        assert (lv["knobs"], lv["store"]) == ("0", "off"), lv
        evs = [m["ev"] for m in vm.markers() if m.get("stage") == "uos"]
        assert evs.index("levels") > evs.index("sound"), evs
        assert level(vm) == {"volume": "80", "brightness": "100"}
        check_golden(dump(vm)[1], "first")
        got = colours(settled_shot(vm, tmp_path, "full"))
        assert got <= set(GREEN), got


def test_the_setting_dims_the_screen(board, uos_image, need_mtools, tmp_path):
    cfg = b"[system]\nname = TEST TERMINAL\nbrightness = 60\n"
    with alone(uos_image, board, uos_card(tmp_path, cfg)) as vm:
        wait_ready(vm)
        c = one(vm, "config")
        assert (c["brightness"], c["clamped"]) == ("60", "0"), c
        got = colours(settled_shot(vm, tmp_path, "dim"))
        at60 = green_at(60)
        assert at60[BG] == (6, 16, 8) and at60[NORMAL] == (31, 134, 61), at60
        assert got <= set(at60), got
        assert at60[BG] in got and at60[NORMAL] in got, got
        check_golden(dump(vm)[1], "first")


def test_a_low_setting_stops_at_the_floor(board, uos_image, need_mtools, tmp_path):
    cfg = b"[system]\nname = TEST TERMINAL\nbrightness = 5\n"
    with alone(uos_image, board, uos_card(tmp_path, cfg)) as vm:
        wait_ready(vm)
        c = one(vm, "config")
        assert (c["brightness"], c["clamped"]) == ("20", "1"), c
        assert state(vm)["error"] == "config"


def test_level_sets_the_brightness_live(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        assert level(vm, "brightness", "60") == {"volume": "80", "brightness": "60"}
        got = colours(settled_shot(vm, tmp_path, "dim"))
        assert got <= set(green_at(60)), got
        assert level(vm, "brightness", "100")["brightness"] == "100"
        got = colours(settled_shot(vm, tmp_path, "full"))
        assert got <= set(GREEN), got
        assert GREEN[BG] in got and GREEN[NORMAL] in got, got
        check_golden(dump(vm)[1], "first")


def test_level_refuses_what_is_out_of_range(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        for line in ("level brightness 15", "level brightness 101", "level volume 101",
                     "level volume 4x"):
            assert status(vm, line) == "err bad value", line
        assert status(vm, "level tone 5") == "err bad level"
        assert status(vm, "level volume") == "err unknown command"
        assert level(vm) == {"volume": "80", "brightness": "100"}


def test_the_menu_frame_dims_with_the_text(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, menu_card(tmp_path)) as vm:
        login_menu(vm)
        level(vm, "brightness", "60")
        img = settled_shot(vm, tmp_path, "menu")
        check_golden(dump(vm)[1], "menu_oper")
        at60 = green_at(60)
        assert at60[DIM] == (19, 83, 37), at60
        assert img.getpixel((1, 300)) == at60[BG]
        for xy in ((3, 300), (636, 300), (320, 40)):
            assert img.getpixel(xy) == at60[DIM], (xy, img.getpixel(xy))


def test_level_sets_the_volume_of_the_next_sound(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, login_card(tmp_path, ON_CFG)) as vm:
        wait_ready(vm)
        check_ramp(vm)
        user_prompt(vm)
        for vol in ("60", "0"):
            assert level(vm, "volume", vol)["volume"] == vol
            n = len(key_lines(vm))
            vm.send("A", port=0)
            vm.wait_for(re.compile(r"(?:" + KEY_PCM.pattern + r"[\s\S]*?){" + str(n + 1) + "}"),
                        timeout=TIMEOUT)
            play = key_lines(vm)[n]
            assert play["vol"] == vol, play


def test_the_volume_is_kept_with_the_sound_off(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        assert level(vm, "volume", "35")["volume"] == "35"
        assert level(vm)["volume"] == "35"
        assert not AUDIO.search(vm.serial), vm.serial


def test_level_answers_after_a_panic(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        answer(vm, "fault undef")
        vm.wait_for(IDLE, timeout=TIMEOUT)
        assert level(vm) == {"volume": "80", "brightness": "100"}
        assert status(vm, "level volume 10") == "err not ready"


def test_show_system_names_both_levels(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "ADMIN")
        level(vm, "volume", "35")
        level(vm, "brightness", "60")
        _, _, s = expect(vm, "SHOW SYSTEM", "NORMAL")
        o = out(vm, s)
        assert "Volume 35" in o and "Brightness 60" in o, o
