# The terminal screen (tui)

The `tui` module is the menu-driven terminal screen. It shows a header, a menu of entries and a status area. A person moves through the entries with the arrow keys. The module also holds the pager that many screens use for long text.

All code is pure. It reads no files and touches no hardware. The caller loads every file the model asks for. Nothing is validated on real hardware.

Files: `src/tui/tui.h` (public header), `src/tui/tuicfg.c` (menu parser), `src/tui/tui.c` (model and layout), `src/tui/pager.c` (pager, prefix `pg_`).

## TERMINAL.CFG

Each user's home holds `TERMINAL.CFG`, an INI file. Sub-menus are other `.CFG` files in the same home.

```
[terminal]
title = Site office terminal
header = HEADER.TXT

[entry 1]
label = Read the duty log
type = text
target = DUTY.TXT
privs = 0
```

`[terminal]` keys, both optional:

| Key | Value |
|---|---|
| `title` | 0 to 60 printable characters. Without a title the screen shows the file name. |
| `header` | An 8.3 file name in the home. Its first 8 lines show above the menu. Empty means none. |

`[entry N]` sections, N from 1 to 999 without a leading zero. Entries show in order of N. Gaps are fine.

| Key | Value |
|---|---|
| `label` | Required. 1 to 60 printable characters. |
| `type` | Required. `text`, `menu`, `command`, `device`, `holotape` or `logout`, lower case. |
| `target` | Depends on the type, see below. |
| `privs` | Optional. A decimal or `0x` hex 32-bit mask. The entry shows only when the user holds every bit in it. A user with SYSTEM, bit 0, sees every entry. |

Targets by type:

| Type | Target |
|---|---|
| `text` | A plain 8.3 file name: 1 to 8 of `A-Z 0-9 $ _ -`, an optional `.` and 0 to 3 more. No device, no directory. Stored upper case. |
| `menu` | A plain 8.3 file name with the type `.CFG`. |
| `command` | A command line, 1 to 127 printable characters, kept as written. |
| `device` | A device name, 1 to 15 of `A-Z 0-9 _`, then an action word, 1 to 15 letters. Stored as `NAME WORD` in upper case. |
| `holotape` | Empty for the tape list, or a tape name: 1 to 8 of `A-Z 0-9 $ _ -`, then nothing or `.HTP`. The tape folder of that name comes first, then the loose file `NAME.HTP`. Another name shows `Not a holotape name: NAME`; a name with neither shows `No holotape NAME`. |
| `logout` | Must be empty. |

A plain file name means a menu cannot reach outside the user's home.

Rules:
- At most 16 valid entries per file, hidden ones included. The 17th valid entry and later ones are skipped with `TUI_E_TOO_MANY`.
- A second `[entry N]` with the same N is skipped with `TUI_E_DUP_ENTRY`: the first wins, also when the repeat follows it directly. The parser marks every N from 1 to 999 it saw, valid section or not, so a repeat after an empty or bad first section is refused, however many headers came before.
- A second `[terminal]` is skipped with `TUI_E_DUP_SECTION`: the first wins.
- A `[terminal]` or `[entry N]` section with no keys counts as `TUI_E_EMPTY`. An empty entry is skipped.
- A section error carries the line of the section header.
- A key given twice in a section: the first wins and the error is counted.
- An unknown key in an entry skips the entry. An unknown key in `[terminal]` is ignored.
- An unknown section, and keys before any section, are ignored.
- Every error is counted in `errors`. The first 8 are kept with their code, line and entry number.
- A text that is not valid INI is refused as a whole with `TUI_E_SYNTAX` and its line.
- The INI reader's own limits apply: 255 bytes per line, 127 per value.

## Error codes

| Code | Value | Text |
|---|---|---|
| `TUI_OK` | 0 | ok |
| `TUI_E_ARG` | -1 | bad argument |
| `TUI_E_SYNTAX` | -2 | menu file does not parse |
| `TUI_E_SECTION` | -3 | unknown section |
| `TUI_E_KEY` | -4 | unknown key |
| `TUI_E_DUP_KEY` | -5 | key given twice |
| `TUI_E_ENTRY_NUM` | -6 | bad entry number |
| `TUI_E_DUP_ENTRY` | -7 | entry number given twice |
| `TUI_E_TOO_MANY` | -8 | more than 16 entries |
| `TUI_E_LABEL` | -9 | bad or missing label |
| `TUI_E_TYPE` | -10 | bad or missing type |
| `TUI_E_TARGET` | -11 | bad target for the type |
| `TUI_E_PRIVS` | -12 | bad privilege mask |
| `TUI_E_TITLE` | -13 | bad title |
| `TUI_E_HEADER` | -14 | bad header file name |
| `TUI_E_DEPTH` | -15 | menus nested too deep |
| `TUI_E_STATE` | -16 | not possible now |
| `TUI_E_SPACE` | -17 | buffer too small |
| `TUI_E_EMPTY` | -18 | section has no keys |
| `TUI_E_DUP_SECTION` | -19 | section given twice |

`tui_strerror()` returns the text.

## Public functions

| Function | What it does |
|---|---|
| `tui_cfg_parse` | Parses `TERMINAL.CFG` text for a user's privileges into a `tui_menu_t`. |
| `tui_is_83` | Checks a plain 8.3 file name. |
| `tui_type_name` | Name of an entry type. |
| `tui_strerror` | Text of an error code. |
| `tui_init` | Starts the model for a user with a root menu file. Returns `TUI_ACT_LOAD_MENU`. |
| `tui_key` | One key: an `INPUT_KEY_*` code or `TUI_CHAR(c)`. Returns an action. |
| `tui_event` | One `input_event_t`. Key presses and repeats, and characters. |
| `tui_give_menu` | Answers `TUI_ACT_LOAD_MENU` with the file text. |
| `tui_give_header` | Answers `TUI_ACT_LOAD_HEADER` with the file text. |
| `tui_give_error` | Answers any action with a failure line. |
| `tui_done` | Ends a text, command, device or holotape action, with an optional result line. |
| `tui_set_close` | Close mode: BACK at the top asks to close the menu, not to log out. |
| `tui_map_key` | The held-key rule: which key events reach `tui_key`. |
| `tui_act_name`, `tui_state_name` | Names of actions and states, for markers. |
| `tui_rows` | Rows of entries in the window. |
| `tui_layout` | Fills a caller buffer with the screen lines. |

## The model

The model keeps a stack of up to 8 menus, the selection and the scroll window of each. It never reads a file. It returns an action and the caller answers:

| Action | Fields | The caller |
|---|---|---|
| `TUI_ACT_NONE` | | redraws |
| `TUI_ACT_LOAD_MENU` | `name` | loads the file, calls `tui_give_menu` or `tui_give_error` |
| `TUI_ACT_LOAD_HEADER` | `name` | loads the file, calls `tui_give_header` or `tui_give_error` |
| `TUI_ACT_SHOW_TEXT` | `name` | loads the file, shows it with the pager, calls `tui_done` or `tui_give_error` |
| `TUI_ACT_COMMAND` | `text` | runs the command line, calls `tui_done` with one result line |
| `TUI_ACT_DEVICE` | `name`, `word` | acts on the device, calls `tui_done` with one result line |
| `TUI_ACT_HOLOTAPE` | `name`, empty for the list | runs the holotape reader, calls `tui_done` |
| `TUI_ACT_LOGOUT` | | logs the user out |
| `TUI_ACT_CLOSE` | | close mode only: closes the menu |

While an action is out, keys are ignored. After it the menu comes back with the selection kept. A result or error line shows until the next key. That key also does its normal job.

A sub-menu that fails to load leaves the parent menu shown with the error line. A menu file that does not parse shows `Bad menu file NAME (line L)`. A file with skipped errors loads and shows `NAME: E errors, first: TEXT (line L)`.

## Keys

In a menu:

| Key | Does |
|---|---|
| UP, DOWN | Move the selection, with wrap. |
| 1 to 9 | Select entry 1 to 9. A number past the last entry is ignored. |
| ENTER, SELECT, dial push | Choose the selected entry. |
| BACK, LEFT | Go up a level. At the top level, ask to log out. |

Choosing a `menu` entry at depth 8 shows `Menus nest 8 deep at most` and loads nothing.

At the log out question: ENTER or SELECT logs out, BACK or LEFT returns to the menu. Other keys are ignored.

In close mode, set with `tui_set_close()` after `tui_init()`, the question is `Close the menu? ENTER: yes  BACK: no` and ENTER returns `TUI_ACT_CLOSE`. A `logout` entry still returns `TUI_ACT_LOGOUT`.

`tui_map_key(is_char, code, repeat)` applies the held-key rule before `tui_key()`. Key presses pass. Repeats pass for UP and DOWN only, so a held ENTER chooses once and a held BACK goes up one level. Typed `1` to `9` give `TUI_CHAR()`, CR and LF give SELECT, and other characters are dropped. It returns 0 for an event to drop.

## Layout

`tui_layout()` fills an array of `tui_line_t`: row, column, attribute (`TUI_A_NORMAL`, `TUI_A_DIM`, `TUI_A_INVERSE`) and text. Every line starts at column 1 and holds at most 78 characters. Blank rows are left out. `TUI_LINES_MAX` (30) lines always suffice. A smaller buffer gives `TUI_E_SPACE`.

| Row | Content | Attribute |
|---|---|---|
| 0 | the system name, `UOS` when none is given | normal |
| 1 | the menu title, or its file name | normal |
| 2 | a rule of 78 `-` | dim |
| 3 to 10 | up to 8 header lines | normal |
| after a blank row, to 26 | the entries: `> Label` for the selection, `  Label` for the others; `(no entries)` when none | selection inverse, others normal |
| 27 | the result, error or log out question | normal |
| 28 | the breadcrumb, titles joined by ` / `; a long trail keeps its end after `...` | dim |
| 29 | the key hint, at most 78 characters | dim |

The entry window has 23 rows minus the header lines: 15 rows with 8 header lines. The window scrolls to keep the selection visible.

Header lines are cut at 78 characters. Tabs become spaces to the next multiple of 8. Other control bytes show as `?`.

Footer hints:

| State | Hint |
|---|---|
| menu, top level | `UP/DOWN: move  1-9: pick  ENTER: choose  BACK: log out`, or `BACK: close` in close mode |
| menu, sub-menu | `UP/DOWN: move  1-9: pick  ENTER: choose  BACK: up a level` |
| no entries | `BACK: log out` or `BACK: up a level` |
| log out question | `ENTER: log out  BACK: stay`, or `ENTER: close  BACK: stay` |
| action out | `Please wait` |
| logged out | `Logged out`, or `Closed` |

With the matrix keyboard active, `menu_draw()` shows each fixed row in its keyboard form through `uos_key_hint()`: `UP/DOWN` becomes `ALT+I/K` and `ENTER` becomes `RETURN`. The top-level hint reads `ALT+I/K: move  1-9: pick  RETURN: choose  BACK: log out`, and the question reads `Log out? RETURN: yes  BACK: no`. Only the footer row and the question's message row go through it. Titles, labels, header lines and messages come from data and keep their text.

## The pager

`pg_init()` takes a text buffer the caller keeps alive, a width from 8 to 80 and a height from 1 to 30.

- Lines end at LF, CR LF or a lone CR. A final line end adds no empty line. An empty text has 0 lines.
- Tabs move to the next multiple of 8.
- A line longer than the width breaks after the last blank before the width. Blanks at a break are dropped. A word longer than the width is split. Leading blanks are not a break point.
- Control bytes other than tab show as `?`.

The index is one offset per 64 wrapped lines, in a `uint32_t` buffer the caller passes. Each wrapped line uses at least one byte of text, so `PG_MARKS_FOR(len)`, `len / 64 + 2` entries, always suffices. A 64 KiB text needs at most 1026 entries, 4104 bytes. A smaller buffer gives `PG_E_SPACE`. Finding a line walks at most 63 lines from its mark.

| Function | What it does |
|---|---|
| `pg_init` | Wraps the text and builds the index. |
| `pg_lines`, `pg_pages`, `pg_max_top` | Line count, page count (0 for no lines), last top line. |
| `pg_line_down`, `pg_line_up`, `pg_page_down`, `pg_page_up`, `pg_home`, `pg_end` | Move, clamped at both ends. |
| `pg_visible` | First line and count to draw. |
| `pg_line` | Copies one wrapped line, tabs expanded. The buffer needs width + 1 bytes. |
| `pg_status` | `line A to B of N`, or `line 0 to 0 of 0`. |
| `pg_key` | Applies a key. Returns `PG_EXIT` when the person leaves. |

Pager keys:

| Key | Does |
|---|---|
| UP, `k` | One line up |
| DOWN, `j` | One line down |
| LEFT, F1, `b` | One page up |
| RIGHT, SELECT, F2, space | One page down |
| F3, `g`, character 1 | First page |
| F4, `G`, character 5 | Last page |
| BACK, `q` | Leave |

The matrix keyboard sends character 1 for HOME and character 5 for END, so those keys jump too. So do Ctrl-A and Ctrl-E from a serial terminal.

The pager screen in `src/console/pager.c` leaves only on a pressed BACK. A held BACK does not run on into the screen below. Every other held key keeps moving. It drops `k` and `j` from the matrix keyboard, where K and J carry the down and the left arrow: `cv_pager_skips()` decides. With that keyboard active its status row ends in `  ALT+I/K line  ALT+J/L page  HOME/END  BACK quit` in place of `  UP/DN line  LT/RT page  F3/F4 ends  BACK quit`.

Errors: `PG_E_ARG` (-1), `PG_E_SPACE` (-2), `PG_E_RANGE` (-3, no such line).

## The screen

`src/tui/tuiscr.c` is the glue: the `menu` service, its screen and the `menu` maintenance command. It loads the files the model asks for from the user's home, runs each action and draws the layout. [ARCHITECTURE.md](../ARCHITECTURE.md#terminal-menu) describes when it opens, each action, its markers and its command.

A user whose home holds `TERMINAL.CFG` gets the menu after the login. The file is read and parsed first. `tui_login_choice()` in `tui.c` holds the choice as a pure function: no file gives the shell, a good file the menu. A file that cannot be read, does not parse or has no visible entry is refused, `TUI_WHY_READ`, `TUI_WHY_SYNTAX` or `TUI_WHY_EMPTY`. A refused file gives the menu screen with its error, where BACK only logs out. For `TUI_WHY_EMPTY`, `tui_give_menu()` asks the pure function `tui_empty_why()` what the root menu shows. A file with valid entries hidden by privileges shows `No menu entry for this user in TERMINAL.CFG`. A file with only bad entries keeps the first parser error. A file with no entry and no error shows `No menu entry in TERMINAL.CFG`. A user with `SYSTEM` or `SECURITY` gets the shell with `%UOS-W-BADMENU` in its place. `tui_why_name()` names the reason for the `tui op=check` marker. `RUN TERMINAL` opens it over the shell in close mode. Header `src/tui/tuiscr.h`: `menu_active()` and `menu_screen()`, any context.

## Example content

Only `card/UOS/HOME/OPER` holds a `TERMINAL.CFG`, so OPER is the one default user who gets the menu. It has one entry of each type: the rounds checklist, the `CONTROL.CFG` sub-menu, `SHOW SYSTEM`, the `LIGHT1` device, the holotape list and log out. `CONTROL.CFG` holds device entries for `DOOR1`, `LIGHT1` and `VAULT`, the devices of the shipped `DEVICES.CFG`. The motion sensor `MOTION1` takes no command, so `CONTROL.CFG` reads it with the command `TYPE DEV:MOTION1`. `tests/host/test_card_menus.c` checks every device entry against `DEVICES.CFG` and `dv_command()`. `test_tui_cfg.c` checks that OPER's menu has every type and that ADMIN and GUEST have none.

## Tests

`make test-host` runs `test_tui`, `test_tui_cfg` and `test_tui_pager` from the repository root, so the content test reads `card/UOS/HOME`. `tests/test_menu.py` drives the screen on the four boards. See [TESTING.md](../TESTING.md).
