#ifndef RBX_MONITOR_H
#define RBX_MONITOR_H

#include "../rbx_common.h"

LRESULT CALLBACK monitor_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param);
void toggle_monitor_window(int idx);

#endif /* RBX_MONITOR_H */
