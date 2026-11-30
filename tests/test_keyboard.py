"""The matrix keyboard's boot step and keys. QEMU has no model of the keypad
scanner, so the start always finds no chip, and every key comes from a `kbd`
line of the maintenance port, which goes through the real layout and keymap."""

import time

from test_login import uaf_card
from test_shell import expect, login, out, shell_card
from uos import (TIMEOUT, alone, events, kbd, kbd_chord, one, order, state, uos_card,
                 wait_marker, wait_ready)

CFG = b"[system]\nname = TEST TERMINAL\n"


def cfg_with(value):
    return CFG + b"[input]\nkeyboard = " + value + b"\n"


def wait_keys(vm, n):
    """The `key` markers once there are at least n of them."""
    deadline = time.monotonic() + TIMEOUT
    while True:
        found = events(vm, "key")
        if len(found) >= n:
            return found
        assert time.monotonic() < deadline, (n, vm.serial)
        time.sleep(0.02)


def test_keyboard_absent_and_the_boot_goes_on(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uaf_card(tmp_path)) as vm:
        wait_ready(vm)
        k = one(vm, "keyboard")
        got = [k[f] for f in ("result", "rc", "attach", "setting")]
        assert got == ["absent", "-8", "-41", "auto"], k
        assert int(k["ms"]) < 1000, k
        evs = order(vm)
        assert evs.index("rtc") < evs.index("keyboard") < evs.index("sound"), evs
        assert one(vm, "config")["keyboard"] == "auto"
        assert one(vm, "ready")["screen"] == "login"
        assert state(vm)["error"] == "none"


def test_keyboard_on_with_no_chip_is_an_error(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uaf_card(tmp_path, cfg=cfg_with(b"on"))) as vm:
        wait_ready(vm)
        k = one(vm, "keyboard")
        assert (k["result"], k["setting"]) == ("absent", "on"), k
        assert one(vm, "config")["keyboard"] == "on"
        assert state(vm)["error"] == "keyboard"
        assert one(vm, "ready")["screen"] == "login"


def test_keyboard_off_starts_nothing(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uaf_card(tmp_path, cfg=cfg_with(b"off"))) as vm:
        wait_ready(vm)
        k = one(vm, "keyboard")
        got = [k[f] for f in ("result", "rc", "attach", "setting", "ms")]
        assert got == ["off", "0", "0", "off", "0"], k
        assert vm.script("kbd 22 1", timeout=TIMEOUT).status == "err no keyboard"
        assert state(vm)["error"] == "none"


def test_bad_keyboard_value_keeps_auto(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uaf_card(tmp_path, cfg=cfg_with(b"yes"))) as vm:
        wait_ready(vm)
        cfg = one(vm, "config")
        assert (cfg["bad"], cfg["keyboard"]) == ("1", "auto"), cfg
        assert one(vm, "keyboard")["setting"] == "auto"


def test_config_markers_without_a_file_have_the_field(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board) as vm:
        wait_ready(vm)
        cfg = one(vm, "config")
        assert (cfg["result"], cfg["keyboard"]) == ("skipped", "auto"), cfg
    with alone(uos_image, board, uos_card(tmp_path, cfg=None)) as vm:
        wait_ready(vm)
        cfg = one(vm, "config")
        assert (cfg["result"], cfg["keyboard"]) == ("missing", "auto"), cfg


def test_kbd_lines_type_through_the_layout(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        kbd(vm, "a")
        k = wait_keys(vm, 1)[0]
        assert (k["type"], k["code"]) == ("char", "97"), k
        kbd_chord(vm, ["SHIFT"], "a")
        assert wait_keys(vm, 2)[1]["code"] == "65"
        kbd_chord(vm, ["ALT"], "i")
        k = wait_keys(vm, 3)[2]
        assert (k["type"], k["name"]) == ("key", "up"), k
        kbd(vm, "SHIFT")
        kbd_chord(vm, ["ALT"], "a")
        kbd(vm, "RETURN")
        assert wait_keys(vm, 4)[3]["name"] == "select"
        kbd(vm, "ESC")
        keys = wait_keys(vm, 5)
        assert keys[4]["name"] == "back", keys
        wait_marker(vm, "key", 5)
        assert len(events(vm, "key")) == 5, vm.serial


def test_a_held_key_repeats(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        kbd(vm, "a", hold_ms=900)
        kbd(vm, "RETURN")
        keys = wait_keys(vm, 2)
        while keys[-1].get("name") != "select":
            keys = wait_keys(vm, len(keys) + 1)
        held = keys[:-1]
        assert 3 <= len(held) <= 6, held
        assert all(k["code"] == "97" for k in held), held
        n = len(keys)
        kbd_chord(vm, ["ALT"], "k", hold_ms=900)
        kbd(vm, "RETURN")
        keys = wait_keys(vm, n + 2)
        while keys[-1].get("name") != "select":
            keys = wait_keys(vm, len(keys) + 1)
        held = keys[n:-1]
        assert 3 <= len(held) <= 6, held
        assert all(k["name"] == "down" for k in held), held


def test_show_system_has_a_keyboard_line(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "ADMIN")
        _, _, s = expect(vm, "SHOW SYSTEM", "NORMAL")
        assert "Keyboard absent" in out(vm, s), out(vm, s)
