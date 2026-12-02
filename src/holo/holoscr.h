/*
 * The holotape reader screen. Prefix holo_. The shell's RUN verb or a
 * terminal menu starts it with holo_screen_start().
 *
 * Context: loop only (a screen callback, a timer, a posted call). Never
 * from a maintenance command function directly, an IRQ or the panic path.
 */
#ifndef UOS_HOLOSCR_H
#define UOS_HOLOSCR_H

#define HOLO_ERR_BUSY       (-1)    /* the reader is already open */
#define HOLO_ERR_SCREEN     (-2)    /* the screen stack is full */
#define HOLO_ERR_NAME       (-3)    /* the tape name breaks hf_tape_name() */

/* Called once when the person leaves the reader, after its screen popped. */
typedef void (*holo_done_fn)(void *ctx);

/*
 * Pushes the reader on the screen stack. It scans SYS$HOLO, one tape per
 * loop pass, then lists the tapes. Reads go through the file system with
 * the logged-in user's rights, or a user's rights with no privilege when
 * nobody is logged in. `done` may be NULL. Returns 0, HOLO_ERR_BUSY or
 * HOLO_ERR_SCREEN.
 */
int holo_screen_start(holo_done_fn done, void *ctx);

/*
 * As holo_screen_start(), then opens tape `tape` once the scan ends, as
 * ENTER on it would: a tape folder's entry list, or the reader for a loose
 * item. `tape` follows hf_tape_name(): 1 to 8 of A-Z 0-9 $ _ -, any case,
 * then nothing or ".HTP". The folder STEM comes first, then the loose file
 * STEM.HTP. NULL or "" is the list. Another name returns HOLO_ERR_NAME and
 * pushes nothing. A tape the list does not hold leaves the list shown with
 * "No holotape NAME", the name as typed in upper case.
 */
int holo_screen_start_tape(const char *tape, holo_done_fn done, void *ctx);

/* Non-zero while the reader is on the stack. Any context. */
int holo_screen_active(void);

#endif
