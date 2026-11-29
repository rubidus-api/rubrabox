#ifndef RBX_SETTINGS_H
#define RBX_SETTINGS_H

#include "../rbx_common.h"

/* The settings window: one place that shows what can be changed and changes it.
 *
 * It owns no state of its own. Every row is a view of a table that already
 * exists - rbx_options.c for the switches, rbx_values.c for the numbers,
 * rbx_keys.c for window/function/keys - so what it writes is what the menu, the
 * command box and the program itself are reading. Nothing here waits for an OK
 * button: a change lands in the settings file and in the running program at the
 * moment it is made, which is the same promise every other control in this
 * program keeps. */

void rbx_settings_toggle_window(void);

/* TRUE while the settings window is waiting for a chord to bind. The message
 * loop asks, because an accelerator is translated before any window sees the
 * key: F1 would otherwise open About on its way to being recorded as F1, and a
 * key that fires what it is being bound to cannot be bound at all. */
BOOL rbx_settings_capturing(void);
LRESULT CALLBACK settings_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param);

#endif /* RBX_SETTINGS_H */
