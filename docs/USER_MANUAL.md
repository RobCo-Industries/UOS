# UOS user manual

This manual is for the person at the terminal. Nothing in UOS is validated on real hardware yet: what follows is how it behaves in the QEMU emulator.

The [quick reference](QUICK_REFERENCE.md) fits on two screens. The person who prepares the card reads the [administrator guide](ADMIN_GUIDE.md).

## Logging in

### What you see

After the boot banner the terminal shows its login screen:

```
ROBCO UNIFIED OPERATING SYSTEM - SECURE ACCESS NODE
TERMINAL: ROBCO TERMINAL
--------------------------------------------------
AUTHORISED PERSONNEL ONLY. EVERY ACCESS ATTEMPT IS RECORDED.
IDENTIFY YOURSELF TO PROCEED.


USERNAME: _
```

Type your user name and press `RETURN`, or Enter on a serial keyboard. Then type your password at `PASSWORD:` and press `RETURN`. The password shows as one `*` per character. Case matters in the password, not in the user name.

The terminal then shows `CHECKING CREDENTIALS...` for a moment. After a good login it greets you by name, lists your privileges and opens your session. When your home holds a menu file, the session is the terminal menu, see [The terminal menu](#the-terminal-menu). Otherwise it is the command line, see [Using the command line](#using-the-command-line). Type `LOGOUT` to leave. The login screen comes back with `SESSION CLOSED.`

With sound on, a good password plays a short rising sound and a bad one a low sound.

The terminal's owner can set a session to close by itself after some time with no key. Then the login screen comes back the same way.

### Mistakes

- A wrong user name or a wrong password gives the same message: `ACCESS DENIED.` with the number of attempts left. The terminal never tells which one was wrong.
- `STOP` or Ctrl-C at `USERNAME:`, or `RETURN` on an empty name, asks for the name again. Nothing is counted.
- `STOP` or Ctrl-C at `PASSWORD:` shows `LOGIN CANCELLED.` and asks for the name again. Nothing is counted.
- `BACK` and `ESC` erase the character before the cursor. On a serial keyboard, Backspace, Delete and Esc do.
- `FN3` erases the character under the cursor. The keyboard has no Del key.

### Lockout

After 3 failed logins in a row, the terminal locks for 30 seconds. The owner can change both numbers. The screen shows `TERMINAL LOCKED: TOO MANY FAILED LOGINS.` and counts down once a second. Every key is ignored until then. Then the login screen comes back with `TERMINAL UNLOCKED. YOU MAY TRY AGAIN.` and the count starts again.

A good login also starts the count again.

The terminal keeps the lock in memory only. A restart clears it.

### Default accounts

A new card has three accounts:

| User | Password | Can |
|---|---|---|
| `ADMIN` | `ADMIN-CHANGE-ME` | everything |
| `OPER` | `OPER-CHANGE-ME` | run the devices. Gets the terminal menu after the login |
| `GUEST` | `GUEST` | read its own files |

This manual prints these passwords, so anyone can read them. Change them before the terminal guards anything: log in as each user and type `SET PASSWORD`, see [Changing your password](#changing-your-password).

### The keyboard

The terminal's keyboard has 65 keys: a block of letters with a number row, `TAB`, `LOCK`, `RETURN`, `BACK`, `STOP`, `END`, two `SHIFT`, two `CTRL` and two `ALT` keys and a space bar, then `HOME`, `FN1`, `FN2`, `FN3` and `ESC` beside the block. It has no Del key, no arrow keys and no F4 key. The arrows are `ALT` with `I` for UP, `J` for LEFT, `K` for DOWN and `L` for RIGHT. `ALT` with any other letter, digit or sign key sends nothing, and so do `TAB` and the space bar with it. `RETURN`, `BACK`, `STOP`, `HOME`, `END`, `ESC` and the `FN` keys do their own job with `ALT` held. `SHIFT` with `FN1` is F4.

| Key | At a prompt: `USERNAME:`, `PASSWORD:`, `$`, a question | In the menu and the holotape reader | In the pager | In the password game |
|---|---|---|---|---|
| A letter, a digit, a sign, the space bar | Types it. `SHIFT` gives the capital or the upper sign. | In the menu, `1` to `9` move to that entry | Space: a page down. `b`: a page up. `g`: the top. `G`: the end. `q`: leave. | Nothing |
| `RETURN` | Sends the line | Chooses the entry, opens the tape or the entry | A page down | Tries the word or the bracket pair |
| `BACK`, `ESC` | Erase the character before the cursor | Go back one step. At the top of the menu: `Log out?` | Leave | Leave. Nothing is counted. |
| `ALT` with `I`, `ALT` with `K` | Earlier and later lines, at `$` and `_$` only | Move the highlight | One line up, one line down | Move the highlight |
| `ALT` with `J`, `ALT` with `L` | Move the cursor | `J`: back one step. `L`: in the reader, opens. | A page up, a page down | Move the highlight |
| `HOME`, `END` | Start and end of the line | Nothing | The top and the end | Nothing |
| `FN1`, `FN2` | Start and end of the line. `FN2` on an empty `USERNAME:` starts the password game. | Nothing | A page up, a page down | Nothing |
| `FN3` | Erases the character under the cursor | Nothing | The top | Nothing |
| `SHIFT` with `FN1` | Nothing | Nothing | The end | Nothing |
| `STOP`, or `CTRL` with `C` | Clears the line, or stops the running command | In the menu, stops a command the menu runs | Leaves, and stops the command | Nothing |
| `CTRL` with a letter | `A` start, `E` end, `B` left, `F` right, `D` erases under the cursor, `K` erases to the end, `O` insert or overwrite, `P` and `N` earlier and later lines. `H` is `BACK`, `J` and `M` are `RETURN`. | `H` is `BACK`, `J` and `M` are `RETURN`. Other letters do nothing. | `A` the top, `E` the end. `H` is `BACK`, `J` and `M` are `RETURN`. | `H` is `BACK`, `J` and `M` are `RETURN` |
| `TAB` | Nothing | Nothing | Nothing | Nothing |
| `LOCK` | Capitals for the letters, until pressed again | The same | The same | The same |

- On the system screen, the one that shows when nobody can log in, `SHIFT` with `FN1` restarts the terminal when the notice says so.
- In the halt countdown of `SET HALT`, `RETURN` acts now. `BACK`, `ESC`, `STOP` or `CTRL` with `C` cancel.
- In the pager, `K` and `J` alone do nothing on this keyboard, because they carry arrows. On a serial keyboard `k` and `j` still move a line.
- A key of this keyboard closes the on-screen keyboard, then does its own job. `SHIFT` with `FN1` does not open it.

`LOCK` is the caps lock. It acts on letters only, and with it on, `SHIFT` gives a small letter. The lamp beside it shows its state. Look at it at `PASSWORD:`, where nothing else shows the case.

`TAB` does nothing. `SHIFT`, `CTRL`, `ALT` and `LOCK` alone do nothing on any screen.

A held key repeats after half a second, then about six times a second. Letters, digits and signs repeat too. While the terminal is busy, such as during a long card read, the keyboard keeps about five key presses. More are lost. For the first tenth of a second after UOS starts the keyboard, a press is lost, and a key held while the terminal starts types nothing until you press it again.

The administrator turns the keyboard on or off in `UOS.CFG`, see [Settings](ADMIN_GUIDE.md#settings). The terminal works without it: the serial console and the panel buttons stay. Nothing of the keyboard has run on a real terminal yet. The tests type through the emulator's maintenance port.

### The two knobs

The terminal can have two knobs beside the screen. One sets the volume, the other the screen brightness. Turn a knob clockwise to raise its level and back to lower it.

- Each click of a knob moves its level by 5.
- The volume runs from 0 to 100. The brightness runs from 20 to 100, so the screen never goes dark.
- A turn past the end does nothing. The level stays at its end.
- The volume knob clicks once at the new level, so you hear it.
- The terminal remembers both levels, also after the power goes off. It keeps them 3 seconds after your last turn. A restart or a halt within those 3 seconds loses that last change.
- A turn is not a key press. It does not count as activity for the idle logout.

The knobs are off until the administrator turns them on, see [Settings](ADMIN_GUIDE.md#settings). Nothing of the knobs has run on a real terminal yet.

### Buttons and the on-screen keyboard

On a terminal without a keyboard, the on-screen keyboard is the way to type.


The on-screen keyboard opens over the bottom of the screen when UOS reads a line, such as at `USERNAME:` or `PASSWORD:`. Any panel button opens it, or F4 on a serial keyboard. F4 does nothing else. A key of the matrix keyboard closes it, and `SHIFT` with `FN1` does not open it. One exception: the BACK button on an empty `USERNAME:` line starts the password game, see [Starting](#starting). `BACK` on the keyboard never starts it.

- The arrow buttons move the highlight.
- SELECT types the highlighted key.
- SHIFT switches between capitals and digits, and small letters and signs.
- BKSP erases, LEFT and RIGHT move in the line.
- ENTER sends the line and closes the keyboard.
- CLOSE, or BACK, closes the keyboard and keeps the line.

The password shows as `*` here too.

### When there is no login

If the terminal cannot log anyone in, it shows the system screen instead, with two lines that say why and what to do:

| The screen says | Meaning | What to do |
|---|---|---|
| `USER DATABASE MISSING.` | The card has no `/UOS/SYSUAF.DAT` | Copy the file from a backup |
| `USER DATABASE DAMAGED (...)` | The file is unreadable or broken | Copy the file from a backup |
| `LOGIN IS NOT AVAILABLE WITHOUT A UOS CARD.` | No card | Insert a UOS card |
| `LOGIN IS NOT AVAILABLE: NO /UOS FOLDER.` | The card has no `/UOS` folder | Insert a UOS card |

Then press `SHIFT` and `FN1`, or F4 on a serial keyboard, to restart the terminal. The screen names the right keys.

## Using the command line

After you log in, the terminal shows a line about the shell and the prompt `$`. Type a command and press `RETURN`, or Enter on a serial keyboard. `HELP` lists the commands; `HELP DIRECTORY` explains one. [COMMANDS.md](COMMANDS.md) is the full reference.

```
UOS V0.1.0 command shell. Type HELP for the commands.
$ DIRECTORY
Directory SD0:[HOME.GUEST]

NOTICE.TXT
VISITOR.TXT

Total of 2 files.
$ TYPE NOTICE.TXT
```

### Typing commands

- You may shorten a command: `DIR` for `DIRECTORY`, `SH DEF` for `SHOW DEFAULT`. Upper and lower case are the same.
- Options start with a slash: `DIR /SIZE`. Most take a `/NO` form: `/NOLOG`.
- `ALT` with `I` and `K` bring back earlier and later lines. `ALT` with `J` and `L` move in the line. `BACK` erases. `HOME` and `END` jump to the ends. On a serial keyboard these are UP, DOWN, LEFT, RIGHT and Backspace.
- `STOP` or Ctrl-C clears the line you are typing. While a command runs, it stops it and brings back the prompt, with `%UOS-I-CANCEL`. This works everywhere: in a long copy or listing, in the `TYPE /PAGE` viewer, at a yes or no question, at a password, while you type `CREATE` lines, with the on-screen keyboard open, and in a program. Files already done stay; a file in the middle is not left half-written.
- A line that ends with `-` goes on: the next prompt is `_$`.
- If you leave out something a command needs, it asks: `TYPE` alone asks `_File:`. Press `STOP` or Ctrl-C to drop the command.
- Messages look like `%UOS-E-FNF, file not found`. The letter after the first dash says how it went: `S` done, `I` for your information, `W` a warning, `E` an error.

### Files and folders

Your files are in your home folder, `SD0:[HOME.<you>]`. `SYS$LOGIN:` is a short name for it. `SHOW DEFAULT` says where you are; `SET DEFAULT [.LOGS]` goes into a folder, `SET DEFAULT [-]` goes back up.

| To | Type |
|---|---|
| List files | `DIRECTORY`, `DIR *.TXT /SIZE` |
| Read a file | `TYPE NOTICE.TXT`, or `TYPE NOTICE.TXT /PAGE` to read it a screen at a time |
| Write a new file | `CREATE NOTE.TXT`, then the lines, then a line with only `.` |
| Make a folder | `CREATE [.LOGS] /DIRECTORY` |
| Copy | `COPY NOTE.TXT [.LOGS]` |
| Rename or move | `RENAME NOTE.TXT OLDNOTE.TXT` |
| Delete | `DELETE OLDNOTE.TXT`, or `DELETE *.TXT /CONFIRM` to be asked for each file |

`*` in a name matches anything, `%` one character. With `/CONFIRM`, answer `Y` for yes, `N` or `RETURN` for no, `A` for this file and all the rest, `Q` to stop.

You can read and change your own files only. Other homes and the system files are closed to you unless your account has the privileges for them. The user database, `SYSUAF.DAT`, can only change through `SET PASSWORD` and `AUTHORIZE`.

### Changing your password

Type `SET PASSWORD`. The terminal asks for your old password, the new one, and the new one again. Each shows as `*`. A password is 1 to 32 characters. The change works from your next login.

### Devices

`SHOW DEVICES` lists the doors, lights and sensors the terminal controls, with their states. `DEVICE LIGHT1 ON` switches one; `DEVICE DOOR1` shows one. Each device decides who may use it: a refused command says `%UOS-E-NOPRIV`.

### Other commands

- `SHOW SYSTEM`, `SHOW TIME`, `SHOW USERS`, `SHOW TERMINAL`, `SHOW MEMORY` give the terminal's state. `SHOW SYSTEM` also gives the sound volume and the screen brightness.
- `SET TERMINAL /SCHEME=AMBER` changes the colors: `GREEN`, `AMBER`, `BLUE` or `WHITE`, until the next restart.
- `LOGOUT` ends your session.
- An operator can type `SET HALT` or `SET HALT SHUTDOWN` to stop the terminal, or `SET HALT RESTART` to restart it. Both count down 5 seconds on the bottom row first. `RETURN` acts at once. `BACK`, `ESC`, `STOP` or Ctrl-C cancel, and then nothing happens. On a serial keyboard, Enter acts and Backspace, Delete or Esc cancel. `/NOWAIT` acts at once. `SHUTDOWN` does not cut the power: the terminal halts, the screen stays on, and the power must be switched off and on. `SET HALT RESTART /MAINTENANCE` restarts into the boot agent's maintenance screen. From there the maintenance image can restore the default users when every password is lost, if the card's `BOOT.CFG` allows it. If the request cannot be saved, the terminal says so and stays up.
- A security officer manages the users with `AUTHORIZE`: `AUTHORIZE LIST`, `AUTHORIZE ADD BOB`, `AUTHORIZE MODIFY BOB /DISABLED`, `AUTHORIZE REMOVE BOB`.
- `RUN HOLOTAPE` or `HOLOTAPE` opens the holotape reader, see [Reading holotapes](#reading-holotapes). `HOLOTAPE STORY` opens one tape.
- `RUN HACK` opens the password game's screen. The game plays only at the login prompt, so from a session it tells you why it cannot start. BACK closes it.
- `LOGIN GUEST` ends your session and asks for GUEST's password. `LOGIN` alone shows the login prompt.

## The terminal menu

A user whose home holds `TERMINAL.CFG` gets a menu after the login instead of the command line. On a new card that is OPER.

With sound on, each move of the selection ticks, and so does each step through a text.

When the menu file cannot be read, does not parse or has no entry for you, the menu screen shows the error and BACK only logs you out. A file whose entries all need a privilege you lack shows `No menu entry for this user in TERMINAL.CFG`. A file whose entries are all bad shows its first error. A file with no entry at all shows `No menu entry in TERMINAL.CFG`. Ask the administrator to fix the file. A user with `SYSTEM` or `SECURITY` gets the command line in its place, under the line `%UOS-W-BADMENU, TERMINAL.CFG <text>: command line opened`.

```
 ROBCO TERMINAL
 Operator console

 Operator console. Walk the rounds at the start of every shift.

 > Read the rounds checklist
   Device controls
   Show the system
   Yard lights on or off
   Holotape library
   Log out


 Operator console
 UP/DOWN: move  1-9: pick  ENTER: choose  BACK: log out
```

With the keyboard active, the last row reads:

```
 ALT+I/K: move  1-9: pick  RETURN: choose  BACK: log out
```

The first row is the terminal's name, the second the menu's title. Lines frame the header and the entries. Under them are the message row, the trail of menus you came through, and the keys.

- `ALT` with `I` and `K` move the highlight. Held, they keep moving. These are UP and DOWN.
- The digits 1 to 9 move to that entry.
- `RETURN` chooses the entry, as do Enter and SELECT.
- `BACK`, `ESC` or LEFT goes up one menu. At the top it asks `Log out?`: `RETURN` logs out, `BACK` stays.

Buttons work the same way as keys.

What each kind of entry does:

| Entry | What happens |
|---|---|
| a text | The file opens in the pager. BACK returns to the menu. |
| a menu | The other menu opens. Menus go 8 deep at most. |
| a command | The command runs as you. Its output opens in the pager, and its last message shows on the message row. A question, such as `/CONFIRM`, opens over the menu. `STOP` or Ctrl-C cancels it. |
| a device | The device acts. The message row shows its new state, or why it refused. |
| a holotape | The holotape reader opens on that tape, or on the list. BACK returns. |
| log out | Ends the session at once. |

When something goes wrong, the message row says so in one line, such as `File DUTY.TXT not found`, `Bad menu file TOOLS.CFG (line 4)` or `No holotape STORY`. The menu stays usable.

The menu is your whole session. You reach the command line only through a command entry that the menu offers.

### Writing a menu

Writing a menu is in the [administrator guide](ADMIN_GUIDE.md#writing-a-menu).

## Reading holotapes

A holotape is a folder on the terminal's card, in `SYS$HOLO`, or a single `.HTP` file there. Each tape has a title and a few entries of text: logs, procedures, letters. Tapes of the older one-file format do not read on this terminal: they show as damaged.

Open the reader with `RUN HOLOTAPE` or `HOLOTAPE` at the `$` prompt, or with a holotape entry of your menu. `HOLOTAPE STORY` opens the tape `STORY` at once. A tape name is 1 to 8 letters, digits, `$`, `_` or `-`, then nothing or `.HTP`. Another name gives `%UOS-E-IVSPEC`. When the reader closes, the prompt or the menu comes back.

The holotape reader lists the tapes by name and title. Use `ALT` with `I` and `K`, UP and DOWN, to move the `>` mark, and `RETURN` or SELECT to open a tape. `ALT` with `L`, RIGHT, opens too. The terminal shows `LOADING` with the tape's name while it reads.

An open tape lists its entries by number and title. SELECT shows an entry. A tape of one entry, shown with `.HTP` after its name, opens that entry at once. In the entry, UP and DOWN move one line, LEFT and RIGHT one page, and `HOME` and `END` jump to the top and the end. Press `BACK`, `ESC` or LEFT to go back to the list of entries, BACK again to close the tape, and BACK on the list of tapes to leave the reader.

A held UP or DOWN keeps moving, and a held arrow keeps paging an entry. A held SELECT or BACK acts once: press it again for the next step.

What the reader can tell you:

| The screen says | Meaning |
|---|---|
| `DAMAGED:` and a reason, in place of a title | The tape or the entry is broken. It cannot be opened |
| `(LABEL DAMAGED)` after a tape's name | The tape's title and order are lost. It still opens, entries by name |
| `NOT FOR THIS TERMINAL` | The entry is not text, such as a recording. A terminal cannot play it |
| `This tape holds no text.` | The tape has no entry a terminal can show |
| `NOT CHECKED: select it to try again` | The reader could not read the tape when it opened, for example for lack of memory. Select it to try again |
| `THIS HOLOTAPE COULD NOT BE READ NOW. TRY AGAIN.` | The card did not answer. Try again; if it goes on, check the card |
| `No holotapes found in SYS$HOLO.` | The folder is empty |
| `This card has no holotape folder, SYS$HOLO.` | The card has no tape folder |
| `No card. Insert a UOS card to read holotapes.` | No card is in the terminal |
| `Holotapes in SYS$HOLO: 40, first 32 shown` | The reader lists 32 tapes at most |
| `NOT ENOUGH MEMORY TO LOAD THIS HOLOTAPE.` | Close other work and try again |

The list scrolls when it is longer than the screen. Any user may read the tapes.

## The password game

The terminal keeps a maintenance view of its memory. With some patience you can find a password in it and log in without knowing it. The game logs you in as one account the owner chose, by default `GUEST`, an account with no privileges.

### Starting

At `USERNAME:`, leave the line empty and press `FN2`, or F2 on a serial keyboard. Close any other program first: over one, the game answers `CLOSE THE OPEN PROGRAM: THE GAME STARTS FROM THE LOGIN PROMPT.` On a terminal with panel buttons, press the BACK button instead while the on-screen keyboard is closed. Any other button opens the keyboard. Once the game runs, the arrow buttons and SELECT are enough.

### What you see

The screen shows two columns of memory. Each row starts with an address, such as `0x41D7`, then 12 characters. Among the signs are words, all of the same length. One of them is the password. A long word can run past the end of a row and go on at the start of the next row of the same column.

To the right, the terminal keeps notes of what you tried, the newest at the bottom. Above the memory it shows how many attempts you have left.

### Playing

- `ALT` with `I`, `J`, `K`, `L`, or the arrow keys of a serial keyboard, move the highlight. A word lights up whole.
- `RETURN` or SELECT tries the highlighted word.
- `BACK` or `ESC` leaves the game. Nothing is counted and the login comes back.

A held arrow keeps moving. A held `RETURN` or `BACK` acts once.

With sound on, each cursor move ticks, a wrong word plays the bad password sound, the right word the good one, and a bracket a key click.

A won game clears the count of failed logins, as a right password does.

A wrong word costs one attempt. The terminal shows `Entry denied.` and the likeness.

### Likeness

The likeness is the number of letters of your word that are in the same place in the password. Say the password is `LIST` and you tried `LOST`: `L`, `S` and `T` match in place, so the likeness is 3. Use it to rule words out. A word that does not have that likeness with the word you tried cannot be the password.

### Brackets

Some signs come in pairs on one row: `()`, `[]`, `{}` or `<>`, with no letter between them. Move to the opening sign: the whole pair lights up. `RETURN` or SELECT on it does one of two things:

- `Dud removed.`: one wrong word turns into dots and can no longer be chosen.
- `Tries reset.`: your attempts go back to the full count.

Each pair works once. The password is never removed.

### Winning and losing

The right word shows `Exact match.` and `PASSWORD ACCEPTED.`. A moment later the terminal greets you and opens the session.

When your last attempt fails, the terminal shows `NO ATTEMPT LEFT. THE TERMINAL LOCKS.` Then it locks, as after too many failed logins, with `TERMINAL LOCKED: PASSWORD RECOVERY FAILED.` and a countdown, by default 60 seconds. Every key is ignored until then. Then the login comes back. A restart also clears the lock.

### When the game does not start

| The screen says | Meaning |
|---|---|
| `THE PASSWORD GAME IS TURNED OFF ON THIS TERMINAL.` | The owner turned it off |
| `THE TARGET ACCOUNT CANNOT BE HACKED.` | The owner protected that account |
| `THE PASSWORD GAME HAS NO TARGET ACCOUNT.` | The account does not exist |
| `THE TARGET ACCOUNT IS DISABLED.` | The account is turned off |
| `WORD LIST ... IS MISSING.` or `IS DAMAGED.` | The card's word lists are not usable |

Press `BACK` or `ESC` to go back to the login.
