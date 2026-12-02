# Module holo: holotapes

The holo module reads holotapes. A tape is a folder `/UOS/HOLO/NAME` of text items with a label, or one loose text item `/UOS/HOLO/NAME.HTP`. The pure code checks items and labels in memory, orders the items of a tape, and runs the reader model: the tape list, the entry list of one tape, and the request to show one item in the pager. Nothing here is validated on real hardware.

Files: `src/holo/holoitem.h` and `.c` (items, labels, the order of a tape, prefix `hi_`), `src/holo/holoread.h` and `.c` (the reader model, prefix `hf_`), `src/holo/holoscan.h` and `.c` (the screen's pure rules, prefix `hs_`), `src/holo/holoscr.c` and `holoscr.h` (the screen and the `holo` service), `tools/mkholo.py` (tape builder), `card/UOS/HOLO/` (sample tapes), `tools/holotapes/` (their sources).

UOS reads no older tape. A file of kind 2 with an archive, the format before tape folders, is a damaged loose item.

## What a tape is

```mermaid
flowchart TD
    H["/UOS/HOLO"] --> F["PROCS/ : a tape folder"]
    H --> L["NOTE.HTP : a loose item"]
    H --> X["A$B/ : no tape, never shown"]
    F --> T["TAPE.HTP : the label, kind 5"]
    F --> I["START.HTP, STOP.HTP ... : text items, kind 4"]
```

| Thing | Rule |
|---|---|
| A tape folder | A folder right inside `/UOS/HOLO` whose name `hi_folder_name()` accepts: 1 to 8 of `A-Z 0-9 _ -`, starting with a letter or a digit. A folder of another name is no tape and never shows. |
| A loose item | A `.HTP` file right inside `/UOS/HOLO`. It is a tape of one item. |
| The order of the tapes | The order of the file system layer's listing: the byte values of the upper case names, then the type. A tape folder counts by its name, a loose item by its name without `.HTP`. A folder comes before a loose item of the same name, because `DIR` sorts before `HTP`. |
| How many | The first 32 tapes of that order show. |

## The files

Items and labels are the data items of RobCo-Core `docs/spec/IMAGE_FORMAT.md`: "Data items", "Text payload" and "The label of a tape". The rule that a folder right inside `/UOS/HOLO` is a tape is in the same file, "Stored tapes of a terminal". A text item is kind 4, a label kind 5. `hi_text_open()` and `hi_label_open()` check a whole file in memory: size, at most `HI_FILE_MAX`, 65536 bytes, then `rimg_validate()` steps 1 to 6, kind, format 0, the payload size of the kind, and the META title. The title may be empty: the screen then shows the file name. A label's payload is INI text: `version = 1`, then `[items]` with keys 1 to 31 naming files in order. A label that does not parse is not an error: the title stands and the order is empty, with `damaged` set.

`hi_order()` lists one tape folder: the label's names first, in key order, each once, then the other files by the bytes of their upper case names. It hides kinds 2 and 5 and keeps 32. Every other kind shows.

## Limits

| Limit | Value |
|---|---|
| Item file | `HI_FILE_MAX`, 65536 bytes. A larger file is a damaged item. |
| Text payload | `RIMG_TEXT_MAX`, 32768 bytes |
| Title | `HI_TITLE_MAX`, 63 characters |
| Tapes in the list | `HF_TAPES_MAX`, 32. The scan looks at the first 64 entries of `SYS$HOLO`, `HOLO_SCAN_MAX`; entries past them count as tapes in the total. |
| Files a tape listing reads | `HS_FOLDER_FILES`, the first 64 `.HTP` files of a tape folder in the file system layer's order. This is a limit of the terminal. `hi_order()` then keeps 32. |
| Items in the entry list | `HI_ITEMS_MAX`, 32 |

Memory: the reader keeps its state in one static block of 15024 bytes, measured with `nm` on the raspi2b image: the 64 entries of the scan, the 32 tapes, the 64 files of the listed tape with their titles and kinds, the 32 shown items and the label. The listing adds a static table of 512 bytes, and the screen 2370 bytes of lines. The open item comes from the heap: at most 65537 bytes, `HI_FILE_MAX` and the NUL `vfs_read_all()` adds. One item is open at a time.

## Reader model

`holoread.h`. The caller scans `SYS$HOLO`, reads each tape, and fills one `hf_tape_info_t` per tape: the folder name or the loose file name, the title, whether it is a folder, the label state, and `err`. `err` is `HI_OK`, a `hi_err_t` that says why a loose item is damaged, or `HF_UNCHECKED`: the caller could not read it yet, so its bytes were never checked. An unchecked tape or item can be opened; the load reads it again.

| Screen | UP, DOWN | ENTER | BACK |
|---|---|---|---|
| tape list | move, with wrap | a folder: `HF_ACT_LIST`. A loose item: `HF_ACT_LOAD` when good or unchecked, `HF_ACT_REFUSED` when damaged | `HF_ACT_EXIT` |
| entry list | move, with wrap | a text item: `HF_ACT_LOAD` when good or unchecked, `HF_ACT_REFUSED` when damaged. Another kind: `HF_ACT_FOREIGN` | `HF_ACT_UNLIST`; back to the tape list |
| reading | nothing | nothing | `HF_ACT_CLOSE`; back to the entry list, or to the tape list for a loose item |

On `HF_ACT_LIST` the caller lists the folder and calls `hf_reader_listed()` with the items in the order of `hi_order()`. On `HF_ACT_LOAD` it reads the file and calls `hf_reader_loaded()`, which checks it with `hi_text_open()`. On success the model goes to reading and gives `HF_ACT_SHOW` with the title, or the file name when the title is empty, and the text. On a failure the model stays and returns the code, and the caller marks the item. On `HF_ACT_CLOSE` the caller may free the item's buffer.

Layout of both list screens, 30 lines of at most 78 characters:

| Line | Tape list | Entry list |
|---|---|---|
| 0 | `UOS HOLOTAPE READER` | same |
| 1 | `Holotapes in SYS$HOLO: N` | `Tape: <title>` |
| 2 | 78 `-` | same |
| 3 to 27 | `> PROCS        <title>`, the name padded to 12 | `> 01  <title>` |
| 28 | 78 `-` | same |
| 29 | `UP/DOWN move   ENTER open tape   BACK leave reader` | `UP/DOWN move   ENTER read entry   BACK tape list` |

Line 29 is `HF_ROW_FOOTER`. With the matrix keyboard active the screen shows it as `ALT+I/K move   RETURN open tape   BACK leave reader` or `ALT+I/K move   RETURN read entry   BACK tape list`.

The rows of the tape list:

| Tape | Row text after the name |
|---|---|
| A folder with a good label | the label's META title, or the folder name when it is empty |
| A folder with no label, or whose `TAPE.HTP` is a valid item of another kind | the folder name. A `TAPE.HTP` of kind 4 shows as a text item in the entry list. |
| A folder whose `TAPE.HTP` fails its checks before its kind is known, or is kind 5 and fails `hi_label_open()` or is not INI text | `PROCS  (LABEL DAMAGED)`. It still opens: its items come in name order. |
| A good loose item | its META title, or its file name when it is empty |
| A damaged loose item | `DAMAGED: <reason>`, the reason from `hi_err_text()` |
| Not read yet | `NOT CHECKED: select it to try again` |

The rows of the entry list:

| Item | Row text after the number |
|---|---|
| A good text item | its META title, or its file name when it is empty |
| A damaged text item | `DAMAGED: <reason>` |
| An item of another kind | `NOT FOR THIS TERMINAL`. ENTER shows `THIS ITEM IS NOT FOR THIS TERMINAL.` and opens nothing. |
| Not read yet | `NOT CHECKED: select it to try again` |

`>` marks the selection; other rows start with two spaces. An empty tape list shows `  No holotapes found in SYS$HOLO.` and a tape with no item to show `  This tape holds no text.` on line 3. The window holds 25 rows and scrolls to keep the selection in view.

`hf_display_char()` gives the character to draw for a text byte: any byte other than printable ASCII, tab, CR and LF shows as `.`. This is not an error.

## The names

`hf_tape_name()` checks a typed name for the `HOLOTAPE` verb, `RUN HOLOTAPE` with a parameter, a menu's `holotape` target and `holo_screen_start_tape()`: `STEM` or `STEM.HTP`, any case, `STEM` 1 to 8 of `A-Z 0-9 $ _ -`. It writes the name in upper case. A longer name, a path separator, a second dot or another type is refused, never cut. `hf_tape_find()` finds the folder `STEM` first, then the loose file `STEM.HTP`, so `STORY.HTP` opens the tape folder `STORY`. A name that matches neither shows `No holotape NAME`, the name as typed in upper case.

## The screen

`holo_screen_start(done, ctx)` in `holoscr.h` pushes the reader, loop only. It returns 0, `HOLO_ERR_BUSY` when the reader is open, or `HOLO_ERR_SCREEN`. `holo_screen_start_tape()` also opens a named tape once the scan ends: a folder's entry list, or the reader for a loose item. `done(ctx)` runs once after the reader leaves the stack. The holo service registers the `HOLOTAPE` program: `RUN HOLOTAPE` and the `HOLOTAPE` verb check the name, post `holo_screen_start_tape()`, end the command at once, and mark `holo op=program tape= rc=`. The shell owes its prompt until the reader closes. The menu's `holotape` action checks that `SYS$HOLO:[.STEM]` or `SYS$HOLO:STEM.HTP` exists first.

| How it closes | What is on top after |
|---|---|
| BACK on the tape list | The screen it was opened over, with its state |
| Logout or idle timeout in a session | `sess_logout()` removes every screen above the bottom one: the login prompt. The item is freed and `done` runs |
| No card, a damaged item, no memory | The reader stays open with its message line |

The screen follows the model's actions. Every read and listing goes through the file system layer with a `SYS$HOLO` specification, such as `SYS$HOLO:[.PROCS]START.HTP`; buffers are sized from `src/vfs/path.h`.

- The scan lists `SYS$HOLO:*.*` with `vfs_list()` and keeps the tapes `hs_tape_of()` accepts. It reads one tape per loop pass: a folder's `TAPE.HTP` through `hs_label_open()` and `hs_folder_label()`. `hs_label_open()` learns the kind with `hi_kind()` first: a `TAPE.HTP` of any kind but 5, such as 0 or 9, means the tape has no label, a loose item through `hi_text_open()`. Only a file over `HI_FILE_MAX` is damage from a failed read: `toobig`. Every other read error leaves it `unchecked`: no memory, a busy or missing card, a file gone since the listing, a FAT read error that may pass, and no access. `hs_read_err()` makes that choice.
- `HF_ACT_LIST`: it draws `LOADING PROCS ...`, lists `SYS$HOLO:[.PROCS]*.HTP`, then reads one file per loop pass and fills its kind and title with `hs_item_of()`. It learns the kind with `hi_kind()`: the size limits, then validation steps 1 to 3 alone, as the spec's "Unknown kinds" says. Only a text item then gets the full check of `hi_text_open()`. Any kind but 4 that is not hidden lists as `NOT FOR THIS TERMINAL`, a later kind such as 9 too. A file that fails before its kind is known counts as a damaged text item, except `TAPE.HTP`, which counts as the label. The label's order comes from the first `TAPE.HTP` of kind 5 that parses. When the listing ends, `hs_list_label_apply()` sets the tape's title, label state and `err` from the label it just read, before the entry list opens: a label the scan left unchecked gets its title, and one damaged or gone since the scan loses it. BACK during the listing stops it and returns to the tape list.
- `HF_ACT_LOAD`: it draws `LOADING PROCS/START.HTP ...`, reads the file on the next pass, and calls `hf_reader_loaded()`. A check error or a file over the limit marks the item damaged. No heap, no card, a vanished file and any other read error show a line and leave the item as it is. A good load of an unchecked item marks it good and fills its title.
- Load results and refusals go to the message row and, once, to the serial line. The `LOADING` line is on the screen only.
- `HF_ACT_SHOW`: `con_page_text()` with the title. When the pager closes, the screen sends BACK to the model. `HF_ACT_CLOSE`: `vfs_free()` of the item. `HF_ACT_EXIT`: the screen pops.

UP and DOWN move, SELECT or RIGHT is ENTER, BACK or LEFT is BACK. On the matrix keyboard ALT with I and K move, RETURN or ALT with L opens, BACK, ESC or ALT with J goes back. `hs_key()` maps the keys: a held UP or DOWN repeats, ENTER and BACK take only the press, so a held key does one step. Rows starting with `>` show in inverse. The screen adds its own lines with `hs_apply()`:

| Case | Line |
|---|---|
| No card | line 3: `No card. Insert a UOS card to read holotapes.` |
| No `HOLO` folder, or no `/UOS` | line 3: `This card has no holotape folder, SYS$HOLO.` |
| Over 32 tapes | line 1: `Holotapes in SYS$HOLO: N, first 32 shown` |
| A message | line 28, in place of the rule: `** <text>` |

Reads use the session's file context and privileges, or no privilege when nobody is logged in: `SYS$HOLO` and its folders are readable by every user. See [ARCHITECTURE.md](../ARCHITECTURE.md#holotape-reader) for the load times.

### Markers

| Marker | When |
|---|---|
| `holo op=open`, `holo op=exit` | The reader enters and leaves the stack |
| `holo op=tape i= file= kind=folder label=<ok\|none\|damaged\|unchecked> result= bytes= us= rc=` | One per scanned tape folder. `bytes` is the label's size |
| `holo op=tape i= file= kind=item result= bytes= us= rc=` | One per scanned loose item. `result` is the `hf_err_name()` word |
| `holo op=scan result=<list\|empty\|nocard\|nofolder\|error> total= kept= damaged= unchecked= rc=` | The scan ended. The counts are tapes |
| `holo op=item tape= file= kind= result= bytes= rc=` | One per file the listing of a tape reads |
| `holo op=items tape= result=<list\|empty\|back\|nocard\|gone\|retry\|nomem> total= shown= damaged= other= left= rc=` | The listing of a tape ended. `total`: files read. `shown`: items in the entry list. `damaged`: shown text items that are damaged. `other`: shown items of another kind. `left`: files `hi_order()` left out |
| `holo op=want tape= result=<found\|missing>` | A named tape after the scan |
| `holo op=program tape= rc=` | `RUN HOLOTAPE` or `HOLOTAPE` posted the reader |
| `holo op=load file= result=<ok\|nomem\|nocard\|gone\|damaged\|retry> why= bytes= us= ticks=` | A load ended. `file` is `TAPE/ITEM.HTP` for an item of a tape folder and the file name for a loose item. `result=refused` for a damaged item, `result=foreign` for another kind, with no other keys. `retry`: a read error that is not about the item, with `THIS HOLOTAPE COULD NOT BE READ NOW. TRY AGAIN.` |
| `holo op=show tape= entry= bytes= rc=` | An item opens in the pager. `entry` is its number in the entry list, 0 for a loose item |
| `holo op=close file=` | The open item's buffer is freed. `file` as for `op=load` |
| `holo result=<busy\|range\|screen\|gone\|covered>` | A `holo` command did nothing. `covered`: another screen is over the reader. `gone`: the reader the pick was meant for closed before the pick ran, or none is open |

### The command

| Command | Does |
|---|---|
| `holo open` | Posts `holo_screen_start()` |
| `holo list` | One line per tape: `tape i= file= kind=<folder\|item> label= err= title=`, the title with `%XX` for blanks, `label=-` for a loose item |
| `holo items` | One line per item of the listed tape: `item i= file= kind= err= title=` |
| `holo pick <n>` | Moves the selection of the shown list, tapes or items, to row `n`, then ENTER. The posted call carries `n` and the reader it was meant for. A covered reader refuses with `holo result=covered` |
| `holo state` | `holo state= scan= screen= tapes= total= sel= entry= open= msg= pending=`. `state` is `closed`, `scan`, `list`, `listing`, `loading` or `reading`. `open` is the open item as in `op=load`, or `none`. `pending` counts input events not handled yet, posted commands and a running scan, listing or load |
| `holo hog` | Test builds only: takes the heap until the largest text item does not fit; a second call gives it back |

`holo list` and `holo items` print nothing while the reader is closed or scans.

## The tool

```
mkholo.py build --title TEXT --out FOLDER [--rimg PATH] SOURCE
mkholo.py list [--rimg PATH] FOLDER
mkholo.py check [--rimg PATH] FOLDER...
```

`build` writes a tape folder: one text item `NAME.HTP` per `.TXT` file of `SOURCE` and the label `TAPE.HTP` with `--title` and the order. Without `ORDER.TXT`, the first line of each file is the entry title and the rest is the text, in name order. With `ORDER.TXT`, each line that is not blank and does not start with `#` holds a file name, spaces, and the entry title; every `.TXT` file must be listed once. Every file comes from the library's `rimg.py data`. An existing output folder may hold only the files the build writes again; a symbolic link in it, or as it, stops the build.

`list` prints the title and the items in the order a terminal shows, and fails on a folder that `check` refuses. `check` validates tape folders as the C module does, and refuses a label that `rimg.py data` would refuse: a name that is no `NAME.HTP`, a bad `start`, or one file named twice. It also refuses a file name or a name in the label whose `NAME` is not 1 to 8 of `A-Z 0-9 _ -`, since a terminal does not list it. `build` refuses such a source name.

Every command takes the first `rimg.py` of `--rimg`, `$ROBCO_CORE/tools/rimg.py`, then `external/robco-core/tools/rimg.py` beside the tool's own `tools/` folder.

| Exit | Meaning |
|---|---|
| 0 | success |
| 1 | bad input or an invalid tape |
| 2 | a file cannot be read or written, or the folder is missing |
| 3 | `rimg.py` not found |
| 64 | usage error |

## Sample tapes

| Folder | Title | Items |
|---|---|---|
| `TECHLOG` | Alder Creek technician's log | 4 |
| `PROCS` | Alder Creek operating procedures | 4, with `ORDER.TXT` |
| `STORY` | The rake with the longer handle | 4 |

Sources are in `tools/holotapes/<TAPE>/`, so the card holds only the `.HTP` files. The text is original lore about a small water pump station. A test rebuilds each tape from its source and compares the bytes.

## Tests

`make test-host` runs `test_holoitem`, `test_holo` and `test_holo_screen`. `tests/test_holo.py` runs the reader in QEMU. `make test-tools` builds `build/host/holocheck` from `tests/host/holocheck.c` and runs `tests/tools/test_mkholo.py` against it. See [TESTING.md](../TESTING.md).
