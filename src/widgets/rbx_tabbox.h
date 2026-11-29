#ifndef RBX_TABBOX_H
#define RBX_TABBOX_H

#include "../rbx_common.h"

/* The tab sub-box: a window's tabs, as a list, on hover.
 *
 * Tabs used to fan out into the taskbox grid, one icon each. That crowded the
 * grid, made the icons unorderable (their order was the strip's, not the
 * reader's), and cost a background enumeration cadence to keep titles fresh.
 * See docs/rfc/RFC-2026-07-tabs-as-task-icons.md, D8.
 *
 * Now a tab-capable window is one icon like any other, and hovering it opens
 * this box: one row per tab, titled and labelled, beside the icon. Enumeration
 * happens when the box opens and never otherwise - nobody looking means
 * nothing asked. */

/* The same box serves every list, because they are the same thing: a short
 * list that belongs to the button under the pointer, placed clear of it,
 * dismissed by leaving. Only what fills it and what activating an entry does
 * differ - the window, the placement and the keys are one copy.
 *
 *   tabs      a window's tabs, on a task icon
 *   folders   the shortcuts that point at a directory, on the Dir button
 *   controls  the pin, the switches and the settings doors, on Set
 *   menu      the options menu, flattened to one level, on Opt
 */
enum {
    RBX_BOX_TABS = 0,
    RBX_BOX_DIRS,
    RBX_BOX_CONTROLS,
    RBX_BOX_MENU
};

/* Open (or re-target) the box for a window, anchored to that icon's rect in
 * screen coordinates. Safe to call repeatedly with the same window. */
void rbx_tabbox_open(HWND target, const RECT *anchor_screen_rc);

/* The folder list, the control list and the options menu, anchored to their
 * toolbar button. */
void rbx_tabbox_open_dirs(const RECT *anchor_screen_rc);
void rbx_tabbox_open_controls(const RECT *anchor_screen_rc);
void rbx_tabbox_open_menu(const RECT *anchor_screen_rc);

/* Repaint and re-theme the box if it exists: theme, scheme, or values changed. */
void rbx_tabbox_invalidate(void);
void rbx_tabbox_refresh_theme(void);

/* Which list is up, or RBX_BOX_TABS when nothing is. */
int rbx_tabbox_mode(void);

/* A wheel notch while the pointer is over the box. The lists that hold values
 * answer - a value row of Set or Opt. TRUE when it was used. */
BOOL rbx_tabbox_handle_wheel(short delta);

/* TRUE while the pointer is inside the open box. */
BOOL rbx_tabbox_pointer_over(void);

/* Give the box the keyboard: the rows answer the arrows, Enter picks one, and
 * the selected row is drawn as selected. Called when a button was activated by
 * a key rather than pointed at, because "I pressed Space on it" is a statement
 * about where the keyboard should be. */
void rbx_tabbox_enter(void);

/* Close it if it is up. */
void rbx_tabbox_close(void);

BOOL rbx_tabbox_is_open(void);

/* The window the open box belongs to, or NULL. */
HWND rbx_tabbox_target(void);

/* The box's own window, for hit tests by the taskbox's hover timer. */
HWND rbx_tabbox_window(void);

/* Fold in a worker answer that has just arrived; called on RBX_MSG_TABS_READY.
 * Does nothing when the box is closed. */
void rbx_tabbox_refresh(void);

/* A key pressed while the box is up. TRUE when the box consumed it: arrows and
 * Enter and Escape, and the label keys - the box has no focus of its own, so
 * the toolbar hands its keys here first. */
BOOL rbx_tabbox_handle_key(WPARAM key);

/* The pointer moved somewhere in the taskbox or the toolbar: the box closes
 * when the pointer is neither on it nor on the icon it belongs to. */
void rbx_tabbox_pointer_moved(void);

LRESULT CALLBACK tabbox_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param);

#endif /* RBX_TABBOX_H */
