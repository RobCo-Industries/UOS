/*
 * The matrix keyboard's boot step. Pure: src/kernel/keyboard.c. The step
 * in main.c starts the library's keyboard backend unless UOS.CFG
 * [input] keyboard is off.
 */
#ifndef UOS_KEYBOARD_H
#define UOS_KEYBOARD_H

#define UOS_KBD_REPEAT_MS   500     /* first repeat of a held key */
#define UOS_KBD_RATE_MS     150     /* then one repeat every */

/* The boot step's results. */
#define UOS_KBD_R_ACTIVE    0
#define UOS_KBD_R_ABSENT    1
#define UOS_KBD_R_OFF       2
#define UOS_KBD_R_ERROR     3

/*
 * The result from the setting, UOS_KBD_*, what input_kbd_start() returned
 * and input_kbd_attach_rc(). The setting off gives OFF whatever the rest.
 * A start that found no chip, with nothing at the address, gives ABSENT.
 * Any other failed start gives ERROR.
 */
int uos_kbd_result(int setting, int start_rc, int attach_rc);

/* "active", "absent", "off", "error"; "unknown" otherwise. */
const char *uos_kbd_result_name(int result);

/* 1 when the result is a fault: ERROR, or ABSENT with the setting on. */
int uos_kbd_fault(int setting, int result);

/* The SHOW SYSTEM word: "lost" for ACTIVE with INPUT_KBD_LOST, else the result's name. */
const char *uos_kbd_show(int result, int status);

#endif
