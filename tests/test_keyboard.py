"""The matrix keyboard's boot step and keys, and typing with it: the line editor,
the login, the game, the menu and the on-screen keyboard. QEMU has no model of the keypad
scanner, so the start always finds no chip, and every key comes from a `kbd`
line of the maintenance port, which goes through the real layout and keymap."""

import time

from test_console import line_row, start_read
from test_hack import at_login, hack_card
from test_hack import cfg as hack_cfg
from test_hack import state as hack_state
from test_login import n_marks, sess_state, uaf_card
from test_menu import act, login_menu, menu_card, menu_state, stack, wait_menu
from test_shell import expect, login, out, shell_card
from uos import (TIMEOUT, alone, answer, dump_until, events, kbd, kbd_chord, kbd_lines,
                 kbd_type, KBD, key, one, order, state, uos_card, wait_marker, wait_ready)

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


def press_return(vm):
    kbd(vm, "RETURN")


def test_login_with_shift_and_with_the_lock(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uaf_card(tmp_path)) as vm:
        wait_ready(vm)
        wait_marker(vm, "login state=user", 1)
        kbd_type(vm, "guest")
        press_return(vm)
        wait_marker(vm, "login state=pass", 1)
        shift = KBD["SHIFT"]
        lines = [f"kbd {shift} 1"]
        for ch in "guest":
            lines += [f"kbd {KBD[ch]} 1", f"kbd {KBD[ch]} 0"]
        kbd_lines(vm, lines + [f"kbd {shift} 0"])
        press_return(vm)
        assert wait_marker(vm, "login user=GUEST", 1)["result"] == "ok"
        wait_marker(vm, "session screen=shell", 1)
        kbd_type(vm, "logout")
        press_return(vm)
        wait_marker(vm, "session state=end", 1)
        wait_marker(vm, "login state=user", 2)
        kbd(vm, "LOCK")
        kbd_type(vm, "admin")
        press_return(vm)
        wait_marker(vm, "login state=pass", 2)
        kbd_type(vm, "admin-change-me")
        press_return(vm)
        assert wait_marker(vm, "login user=ADMIN", 1)["result"] == "ok"
        wait_marker(vm, "session screen=shell", 2)
        kbd_type(vm, "logout")
        press_return(vm)
        wait_marker(vm, "session state=end", 2)
        wait_marker(vm, "login state=user", 3)
        kbd(vm, "LOCK")
        kbd_type(vm, "guest")
        press_return(vm)
        wait_marker(vm, "login state=pass", 3)
        kbd_type(vm, "guest")
        press_return(vm)
        assert wait_marker(vm, "login user=GUEST", 2)["result"] != "ok"
        assert "USERNAME: guest" in vm.serial, vm.serial
        assert "USERNAME: ADMIN" in vm.serial, vm.serial


def test_stop_and_ctrl_c_cancel_a_line(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        start_read(vm, "- 40 Word:", 1)
        kbd_type(vm, "ab")
        kbd(vm, "STOP")
        wait_marker(vm, "line result=cancel", 1)
        start_read(vm, "- 40 Word:", 2)
        kbd_type(vm, "ab")
        kbd_chord(vm, ["CTRL"], "c")
        wait_marker(vm, "line result=cancel", 2)


def test_editing_keys_in_a_line(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        start_read(vm, "- 40 Word:", 1)
        row, _ = line_row(vm)

        def shows(text):
            dump_until(vm, lambda rows: rows[row] == ("Word: " + text).rstrip())

        kbd_type(vm, "bcd")
        shows("bcd")
        kbd(vm, "HOME")
        kbd_type(vm, "a")
        shows("abcd")
        kbd(vm, "END")
        kbd_type(vm, "e")
        shows("abcde")
        kbd(vm, "FN1")
        kbd(vm, "FN3")
        shows("bcde")
        kbd_chord(vm, ["CTRL"], "d")
        shows("cde")
        kbd(vm, "FN2")
        kbd_chord(vm, ["ALT"], "j")
        kbd_type(vm, "x")
        shows("cdxe")
        kbd_chord(vm, ["ALT"], "l")
        kbd(vm, "BACK")
        shows("cdx")
        kbd(vm, "ESC")
        shows("cd")
        kbd(vm, "TAB")
        shows("cd")
        press_return(vm)
        m = wait_marker(vm, "line result=ok", 1)
        assert (m["len"], m["text"]) == ("2", '"cd"'), m


def test_alt_i_brings_the_last_line_back(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        start_read(vm, "- 40 Word:", 1)
        row, _ = line_row(vm)
        kbd_type(vm, "one")
        press_return(vm)
        wait_marker(vm, "line result=ok", 1)
        start_read(vm, "- 40 Word:", 2)
        kbd_chord(vm, ["ALT"], "i")
        dump_until(vm, lambda rows: rows[row] == "Word: one")
        kbd_chord(vm, ["ALT"], "k")
        dump_until(vm, lambda rows: rows[row] == "Word:")
        press_return(vm)
        wait_marker(vm, "line result=ok", 2)


def test_held_keys_repeat_in_a_line(board, uos_image, need_mtools, tmp_path):
    with alone(uos_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        start_read(vm, "- 40 Word:", 1)
        kbd(vm, "a", hold_ms=900)
        press_return(vm)
        text = wait_marker(vm, "line result=ok", 1)["text"].strip('"')
        assert 3 <= len(text) <= 6 and set(text) == {"a"}, text
        start_read(vm, "- 40 Word:", 2)
        kbd_type(vm, "abcdefgh")
        kbd(vm, "BACK", hold_ms=900)
        press_return(vm)
        text = wait_marker(vm, "line result=ok", 2)["text"].strip('"')
        assert 2 <= len(text) <= 5 and "abcdefgh".startswith(text), text
        start_read(vm, "- 40 Word:", 3)
        kbd_type(vm, "abcdefgh")
        kbd(vm, "HOME")
        kbd(vm, "FN3", hold_ms=900)
        press_return(vm)
        text = wait_marker(vm, "line result=ok", 3)["text"].strip('"')
        assert 2 <= len(text) <= 5 and "abcdefgh".endswith(text), text


def test_a_typed_command_runs(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "ADMIN")
        n = n_marks(vm, "cmd state=end")
        kbd_type(vm, "show default")
        press_return(vm)
        assert wait_marker(vm, "cmd state=end", n + 1)["rc"] == "NORMAL"


def test_fn2_starts_the_game_and_back_does_not(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, hack_card(tmp_path, hack_cfg())) as vm:
        wait_ready(vm)
        at_login(vm)
        kbd(vm, "BACK")
        kbd(vm, "ESC")
        sess_state(vm)
        assert n_marks(vm, "login state=hack") == 0, vm.serial
        assert n_marks(vm, "login state=user") == 1, vm.serial
        kbd(vm, "FN2")
        wait_marker(vm, "login state=hack", 1)
        wait_marker(vm, "hack op=start", 1)
        before = hack_state(vm).f["cursor"]
        kbd_chord(vm, ["ALT"], "k")
        moved = hack_state(vm).f["cursor"]
        assert moved != before, (before, moved)
        kbd(vm, "k")
        assert hack_state(vm).f["cursor"] == moved
        kbd(vm, "BACK")
        assert wait_marker(vm, "hack op=end", 1)["result"] == "left"
        wait_marker(vm, "login state=user", 2)


def test_alt_arrows_and_digits_in_the_menu(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, menu_card(tmp_path)) as vm:
        st = login_menu(vm)
        kbd_chord(vm, ["ALT"], "k")
        wait_menu(vm, sel="1")
        kbd_type(vm, "1")
        st = wait_menu(vm, sel="0")
        last = int(st["count"]) - 1
        kbd_chord(vm, ["ALT"], "i")
        wait_menu(vm, sel=str(last))
        kbd_chord(vm, ["ALT"], "k", hold_ms=900)
        assert int(menu_state(vm)["sel"]) >= 2
        kbd_type(vm, "3")
        wait_menu(vm, sel="2")
        press_return(vm)
        act(vm, "command", 1)
        deadline = time.monotonic() + TIMEOUT
        while stack(vm)[-1] != "pager":
            assert time.monotonic() < deadline, stack(vm)
            time.sleep(0.05)
        kbd_type(vm, "q")
        wait_menu(vm, state="menu")
        kbd(vm, "ESC")
        wait_menu(vm, state="confirm")
        kbd_chord(vm, ["ALT"], "j")
        wait_menu(vm, state="menu")


def test_a_matrix_key_closes_the_on_screen_keyboard(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, uos_card(tmp_path)) as vm:
        wait_ready(vm)
        start_read(vm, "- 40 Word:", 1)
        row, _ = line_row(vm)
        key(vm, "f4")
        wait_marker(vm, "osk state=open", 1)
        kbd_type(vm, "a")
        wait_marker(vm, "osk state=closed", 1)
        dump_until(vm, lambda rows: rows[row] == "Word: a")
        key(vm, "f4")
        wait_marker(vm, "osk state=open", 2)
        press_return(vm)
        wait_marker(vm, "osk state=closed", 2)
        assert wait_marker(vm, "line result=ok", 1)["text"] == '"a"'
        start_read(vm, "- 40 Word:", 2)
        kbd_chord(vm, ["SHIFT"], "FN1")
        # A typed z after it proves the loop handled SHIFT with FN1.
        kbd_type(vm, "z")
        dump_until(vm, lambda rows: rows[row] == "Word: z")
        _, fields = line_row(vm)
        assert fields["open"] == "0", fields
        assert n_marks(vm, "osk state=open") == 2, vm.serial
        answer(vm, "button down")
        wait_marker(vm, "osk state=open", 3)
        _, before = line_row(vm)
        key(vm, "down")
        dump_until(vm, lambda rows: line_row(vm)[1]["row"] != before["row"])
        _, after = line_row(vm)
        assert after["open"] == "1", after
