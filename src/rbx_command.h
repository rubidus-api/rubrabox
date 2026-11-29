#ifndef RBX_COMMAND_H
#define RBX_COMMAND_H

#include "rbx_common.h"

/* The command box's language. One line in, printed lines out; the caller owns
 * the echo of the line itself.
 *
 * Returns TRUE when the command deliberately handed the foreground to another
 * window, so the command box knows not to take the keyboard straight back. */
BOOL rbx_command_execute(const WCHAR *line);

/* Append one line to the command box transcript. */
void commandbox_print(const WCHAR *text);
void commandbox_clear(void);

/* The key reference: `help key`, and what the window prints when it opens. */
void rbx_command_print_key_help(void);

/* The command history Shift+Left and Shift+Right walk. Nothing is written to
 * disk; only the cap is a setting. */
void rbx_command_history_add(const WCHAR *line);
void rbx_command_history_reset(void);
/* direction > 0 for older, < 0 for newer. NULL at the end; L"" past the newest. */
const WCHAR *rbx_command_history_step(int direction);
/* Oldest first, so display numbers start at 1 and stay put. */
int rbx_command_history_count(void);
const WCHAR *rbx_command_history_at(int oldest_index);
int rbx_command_history_max(void);
void rbx_command_set_history_max(int value);

#endif /* RBX_COMMAND_H */
