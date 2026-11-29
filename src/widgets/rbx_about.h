#ifndef RBX_ABOUT_H
#define RBX_ABOUT_H

#include "../rbx_common.h"

void show_about_window(void);
LRESULT CALLBACK about_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param);

#endif /* RBX_ABOUT_H */
