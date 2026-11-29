#ifndef RBX_HILITE_H
#define RBX_HILITE_H

#include "../rbx_common.h"

/* An outline drawn around a window on the desktop, to answer "which one is
 * that?" while the pointer rests on its task icon. It never takes the focus and
 * never takes a click - it only says where. */
void rbx_hilite_show(HWND target);
void rbx_hilite_hide(void);
void rbx_hilite_shutdown(void);

#endif /* RBX_HILITE_H */
