#ifndef RBX_AVBOX_H
#define RBX_AVBOX_H

#include <windows.h>

/* Multi-stage Win8 flat Audio / Video Control Center popup (D-U7=B, R1.15). */

enum {
    RBX_AVBOX_SECTION_AUDIO = 0,
    RBX_AVBOX_SECTION_TOPOLOGY = 1,
    RBX_AVBOX_SECTION_DISPLAY = 2
};

void rbx_avbox_open(int section, int monitor_index);
void rbx_avbox_toggle(int section, int monitor_index);
void rbx_avbox_close(void);
BOOL rbx_avbox_is_open(void);
HWND rbx_avbox_window(void);
void rbx_avbox_refresh_theme(void);

LRESULT CALLBACK avbox_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param);

#endif /* RBX_AVBOX_H */
