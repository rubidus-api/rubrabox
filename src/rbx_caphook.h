#ifndef RBX_CAPHOOK_H
#define RBX_CAPHOOK_H

#include "rbx_common.h"

/* A menu on every window's maximize button.
 *
 * Right-click the maximize button of any window and RubraBox offers the same
 * move-and-resize entries the task icons offer. Design and costs are in
 * docs/rfc/RFC-2026-07-caption-button-menu.md.
 *
 * This is the only thing RubraBox does outside its own windows, so it is the
 * only thing that needs a system-wide hook. The hook goes in when the setting
 * is on and comes out when it is off or when the program exits - there is no
 * behaviour left behind for RubraBox not to be running. */

BOOL rbx_caphook_enabled(void);
void rbx_caphook_set_enabled(BOOL enabled);

/* Installs or removes the hook to match the setting. Safe to call repeatedly. */
void rbx_caphook_apply(void);
void rbx_caphook_shutdown(void);

/* Windows silently stops calling a low-level hook that has been too slow, and
 * says nothing: the handle stays valid and the feature just stops. Call this on
 * a slow timer to notice and put the hook back. */
#define RBX_CAPHOOK_WATCHDOG_SECONDS 30
void rbx_caphook_watchdog(void);

/* Posted to the taskbox when a right-click landed on a maximize button;
 * w_param carries the target window. */
#define RBX_MSG_CAPTION_MENU (WM_APP + 40)
void rbx_caphook_show_menu(HWND owner, HWND target);

#endif /* RBX_CAPHOOK_H */
