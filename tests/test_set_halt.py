"""SET HALT counts down before it acts: the row on the bottom of the screen, the
line on the PL011, the markers, Enter that acts at once, the keys that cancel,
the keys it drops, a logout under it, and /NOWAIT. The request file changes only
at the end of the count."""

from uos import (IDLE, TICK_HZ, TIMEOUT, alone, answer, batch, card_names, dump, events, one,
                 wait_ready)
from test_shell import (REBOOTED, login, marks, n_marks, quote, send_line, shell_card,
                        wait_done, wait_marker, wait_state)

LOOP_LATENCY_TICKS = 1
HOST_ALLOWANCE_TICKS = 20
CANCELLED = "%UOS-I-CANCEL, operation cancelled"
HALTED = "SYSTEM HALTED. RESTART THE TERMINAL BY POWER."
RESTART_5 = "SYSTEM RESTARTS IN 5 SECONDS.  ENTER: NOW  BACK OR CTRL-C: CANCEL"


def start(vm, line):
    """Starts `line` with `sh run` and returns once the countdown started: the
    counts for wait_done() and the start marker."""
    n = n_marks(vm, "countdown state=start")
    vm.s4_before = n_marks(vm, "countdown s=4")
    c = send_line(vm, line)
    return c, wait_marker(vm, "countdown state=start", n + 1)


def past_guard(vm):
    """Waits for the `countdown s=4` of the last start: a second has gone, Enter
    now acts."""
    wait_marker(vm, "countdown s=4", vm.s4_before + 1)


def bottom(vm):
    _, rows = dump(vm)
    return rows[-1].rstrip()


def screens(vm):
    fields = dict(f.split("=", 1) for f in answer(vm, "screens")[0].split()[1:])
    return fields["stack"].split(",")


def ended_by_key(begin, end, result):
    assert end["result"] == result, end
    assert int(end["t"]) - int(begin["t"]) < 5 * TICK_HZ, (begin, end)


def no_file(sd):
    return "MAINT.REQ" not in card_names(sd, "ROBCO")


def test_full_count(board, hooks_image, need_mtools, tmp_path):
    """The count runs out: 4, 3, 2, 1, then the restart."""
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT RESTART")
        assert (begin["what"], begin["s"]) == ("restart", "5"), begin
        assert bottom(vm).startswith("SYSTEM RESTARTS IN"), bottom(vm)
        end = wait_marker(vm, "countdown state=end", 1)
        assert end["result"] == "zero", end
        took = int(end["t"]) - int(begin["t"])
        assert 5 * TICK_HZ <= took <= 5 * TICK_HZ + LOOP_LATENCY_TICKS + HOST_ALLOWANCE_TICKS, \
            (begin, end)
        left = [m["s"] for m in events(vm, "countdown") if "state" not in m]
        assert left == ["4", "3", "2", "1"], left
        vm.wait_for(REBOOTED, timeout=TIMEOUT)
        assert events(vm, "reboot")[0]["source"] == "shell"
        assert vm.serial.count(RESTART_5) == 1


def cancel_with(vm, sd, how, n):
    c, begin = start(vm, "SET HALT RESTART /MAINTENANCE")
    how()
    end = wait_marker(vm, "countdown state=end", n)
    ended_by_key(begin, end, "cancel")
    res, cmd, _ = wait_done(vm, c)
    assert cmd["rc"] == "CANCEL" and res == CANCELLED, (res, cmd)
    wait_state(vm, state="prompt", kind="cmd")
    assert not bottom(vm).startswith("SYSTEM RESTARTS"), bottom(vm)


def test_cancel_by_each_key(board, hooks_image, need_mtools, tmp_path):
    """Ctrl-C and a lone Esc on the PL011, BACK from the port and the BACK
    button each cancel. Nothing is written, nothing restarts."""
    sd = shell_card(tmp_path, {"/ROBCO/": b""})
    with alone(hooks_image, board, sd) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        cancel_with(vm, sd, lambda: vm.send("\x03"), 1)
        cancel_with(vm, sd, lambda: vm.send("\x1b"), 2)
        cancel_with(vm, sd, lambda: answer(vm, "key back"), 3)
        cancel_with(vm, sd, lambda: answer(vm, "button back"), 4)
        assert not events(vm, "maint_req")
        assert not events(vm, "reboot") and not events(vm, "halt")
    assert no_file(sd)


def test_other_keys_do_nothing(board, hooks_image, need_mtools, tmp_path):
    """An arrow, typed text and a second command change nothing. The typed text
    never reaches the next prompt."""
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT RESTART")
        answer(vm, "key up")
        vm.send("abc")
        answer(vm, "sh run " + quote("SHOW TIME"))
        wait_marker(vm, "sh run=refused rc=-2", 1)
        assert screens(vm)[-1] == "countdown"
        assert not marks(vm, "countdown state=end")
        vm.send("\x03")
        res, cmd, _ = wait_done(vm, c)
        assert cmd["rc"] == "CANCEL", cmd
        st = wait_state(vm, state="prompt", kind="cmd")
        _, rows = dump(vm)
        assert not any(r.rstrip().endswith("$ abc") or r.rstrip().endswith("$abc")
                       for r in rows), rows
        assert st["state"] == "prompt", st


def test_enter_of_the_typed_line(board, hooks_image, need_mtools, tmp_path):
    """The Enter that sends the line does not end the count, nor does an Enter
    at once. An Enter after the guard does."""
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        out = batch(vm, ["type SET HALT RESTART", "key select"])
        assert [s for s, _ in out] == ["ok", "ok"], out
        wait_marker(vm, "countdown state=start", 1)
        assert screens(vm) == ["shell", "countdown"]
        assert not [m for m in events(vm, "countdown") if m.get("state") == "end"]
        vm.send("\x03")
        end = wait_marker(vm, "countdown state=end", 1)
        assert end["result"] == "cancel", end
        wait_state(vm, state="prompt", kind="cmd")
        c, begin = start(vm, "SET HALT")
        past_guard(vm)
        answer(vm, "key select")
        end = wait_marker(vm, "countdown state=end", 2)
        ended_by_key(begin, end, "skip")
        vm.wait_for(IDLE, timeout=TIMEOUT)
        one(vm, "halt")


def test_enter_skips_restart(board, hooks_image, need_mtools, tmp_path):
    sd = shell_card(tmp_path, {"/ROBCO/": b""})
    with alone(hooks_image, board, sd) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT RESTART /MAINTENANCE")
        past_guard(vm)
        answer(vm, "key select")
        end = wait_marker(vm, "countdown state=end", 1)
        ended_by_key(begin, end, "skip")
        m = wait_marker(vm, "maint_req", 1)
        assert (m["op"], m["result"]) == ("write", "written"), m
        vm.wait_for(REBOOTED, timeout=TIMEOUT)
        evs = [(x["ev"], x.get("state")) for x in vm.markers() if x.get("stage") == "uos"]
        assert evs.index(("countdown", "end")) < evs.index(("maint_req", None)), evs
    assert not no_file(sd)


def test_enter_skips_shutdown(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT SHUTDOWN")
        assert begin["what"] == "shutdown", begin
        assert bottom(vm).startswith("SYSTEM SHUTS DOWN IN"), bottom(vm)
        past_guard(vm)
        answer(vm, "button select")
        end = wait_marker(vm, "countdown state=end", 1)
        ended_by_key(begin, end, "skip")
        vm.wait_for(IDLE, timeout=TIMEOUT)
        one(vm, "halt")
        assert not events(vm, "reboot")
        assert bottom(vm) == HALTED


def test_bare_form_halts(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT")
        assert begin["what"] == "shutdown", begin
        past_guard(vm)
        vm.send("\r")
        end = wait_marker(vm, "countdown state=end", 1)
        ended_by_key(begin, end, "skip")
        vm.wait_for(IDLE, timeout=TIMEOUT)
        one(vm, "halt")


def test_nowait(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        send_line(vm, "SET HALT RESTART /NOWAIT")
        vm.wait_for(REBOOTED, timeout=TIMEOUT)
        wait_ready(vm)
        login(vm, "OPER")
        send_line(vm, "SET HALT /NOWAIT")
        vm.wait_for(IDLE, timeout=TIMEOUT)
        one(vm, "halt")
        assert not events(vm, "countdown")


def test_logout_drops_the_count(board, hooks_image, need_mtools, tmp_path):
    sd = shell_card(tmp_path, {"/ROBCO/": b""})
    with alone(hooks_image, board, sd) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT RESTART /MAINTENANCE")
        # The boot's first USERNAME read may come before or after the login
        # above, so count the reads from here.
        users = n_marks(vm, "login state=user")
        answer(vm, "sess logout")
        end = wait_marker(vm, "countdown state=end", 1)
        assert end["result"] == "abort", end
        cmd = wait_marker(vm, "cmd state=end", c[1] + 1)
        assert cmd["rc"] == "CANCEL", cmd
        wait_marker(vm, "login state=user", users + 1)
        assert not events(vm, "reboot") and not events(vm, "maint_req")
    assert no_file(sd)


def test_failed_write_after_a_skip(board, hooks_image, need_mtools, tmp_path):
    with alone(hooks_image, board, shell_card(tmp_path)) as vm:
        wait_ready(vm)
        login(vm, "OPER")
        c, begin = start(vm, "SET HALT RESTART /MAINTENANCE")
        past_guard(vm)
        answer(vm, "key select")
        res, cmd, _ = wait_done(vm, c)
        assert cmd["rc"] == "NOMAINT", (res, cmd)
        assert not events(vm, "reboot")
        wait_state(vm, state="prompt", kind="cmd")
        res, cmd, _ = wait_done(vm, send_line(vm, "SHOW DEFAULT"))
        assert cmd["rc"] == "NORMAL", cmd
