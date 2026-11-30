/* The matrix keyboard's boot step rules. Pure. */

#include <stddef.h>

#include <robco/input.h>
#include <robco/kbd.h>

#include "uos_keyboard.h"
#include "uos_settings.h"

static const char *const names[] = { "active", "absent", "off", "error" };

int uos_kbd_result(int setting, int start_rc, int attach_rc)
{
    if (setting == UOS_KBD_OFF) {
        return UOS_KBD_R_OFF;
    }
    if (start_rc == 0) {
        return UOS_KBD_R_ACTIVE;
    }
    if (start_rc == INPUT_ERR_NO_CHIP && attach_rc == KBD_ERR_ABSENT) {
        return UOS_KBD_R_ABSENT;
    }
    return UOS_KBD_R_ERROR;
}

const char *uos_kbd_result_name(int result)
{
    if (result < 0 || (size_t)result >= sizeof(names) / sizeof(names[0])) {
        return "unknown";
    }
    return names[result];
}

int uos_kbd_fault(int setting, int result)
{
    if (result == UOS_KBD_R_ERROR) {
        return 1;
    }
    return setting == UOS_KBD_ON && result == UOS_KBD_R_ABSENT;
}

const char *uos_kbd_show(int result, int status)
{
    if (result == UOS_KBD_R_ACTIVE && status == INPUT_KBD_LOST) {
        return "lost";
    }
    return uos_kbd_result_name(result);
}
