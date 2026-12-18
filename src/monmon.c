/* Monitor Monitoring Tool (monmon.exe, R1.26): the taskbox's monitor preview as
 * a program of its own, in an ordinary window.
 *
 * The client area shows one monitor, letterboxed to its aspect ratio, with the
 * pointer drawn as a crosshair (red; green, blue or yellow while the left,
 * right or middle button is down). A click on the preview follows the in-app
 * preview's rule: when this window is on the monitor shown nothing happens,
 * else the pointer goes to the same place on that monitor and the click lands
 * there. A right-click on the title bar (or Shift+F10) opens a menu that picks
 * the monitor, turns Always on Top on or off, and exits; the title says so.
 * The restored window keeps the monitor's shape however it is sized (R1.28);
 * maximized, it fills the screen, letterboxed.
 *
 * Self-contained: it shares no code with rubrabox.exe except the geometry in
 * monmon_calc.c. The chosen monitor, the window's place and Always on Top are
 * kept in %USERPROFILE%\.rubrabox\monmon.ini, apart from rubrabox's own
 * settings. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 /* GetDpiForWindow: Windows 10 1607 and later */
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>
#include <wchar.h>

#include "monmon_calc.h"

#define RBX_MM_CLASS L"rubrabox_monmon_class"
#define RBX_MM_TITLE L"Monitor Monitoring Tool"
#define RBX_MM_HINT L"(right-click title bar for menu)"
#define RBX_MM_MAX_MONITORS 16
#define RBX_MM_TIMER_REFRESH 1
#define RBX_MM_CMD_EXIT 0x10
#define RBX_MM_CMD_TOPMOST 0x11
#define RBX_MM_MIN_CW 160 /* smallest client size, before the monitor's shape */
#define RBX_MM_MIN_CH 90
#define RBX_MM_CMD_MONITOR 0x100 /* + monitor index */
#define RBX_MM_COUNT(a) (sizeof(a) / sizeof((a)[0]))

typedef struct {
    HMONITOR handle;
    RECT rc;
    BOOL primary;
    WCHAR device[CCHDEVICENAME]; /* GDI name, \\.\DISPLAYn: what the setting is keyed on */
    WCHAR label[64];             /* the monitor's own name, when Windows knows it */
} RbxMmMonitor;

static RbxMmMonitor s_monitors[RBX_MM_MAX_MONITORS];
static int s_monitor_count = 0;
static int s_selected = -1;
static WCHAR s_selected_device[CCHDEVICENAME];
static WCHAR s_ini_path[MAX_PATH];
static int s_preview_tick = 0;
static HDC s_buffer_dc = NULL;
static HBITMAP s_buffer_bmp = NULL;
static HBITMAP s_buffer_old = NULL;
static int s_buffer_w = 0;
static int s_buffer_h = 0;

/* ---- monitors ------------------------------------------------------------ */

/* The friendly name ("DELL U2720Q") of the monitor behind a GDI device name,
 * through DisplayConfig. Left empty when Windows does not say. */
static void mm_friendly_name(const WCHAR *device, WCHAR *out, size_t out_count)
{
    UINT32 path_count = 0, mode_count = 0;
    out[0] = L'\0';
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS ||
        path_count == 0)
        return;
    HANDLE heap = GetProcessHeap();
    DISPLAYCONFIG_PATH_INFO *paths =
        (DISPLAYCONFIG_PATH_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY, path_count * sizeof(*paths));
    DISPLAYCONFIG_MODE_INFO *modes =
        (DISPLAYCONFIG_MODE_INFO *)HeapAlloc(heap, HEAP_ZERO_MEMORY, (mode_count ? mode_count : 1) * sizeof(*modes));
    if (paths && modes &&
        QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes, NULL) == ERROR_SUCCESS) {
        for (UINT32 i = 0; i < path_count; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src;
            ZeroMemory(&src, sizeof(src));
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size = sizeof(src);
            src.header.adapterId = paths[i].sourceInfo.adapterId;
            src.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || lstrcmpiW(src.viewGdiDeviceName, device))
                continue;
            DISPLAYCONFIG_TARGET_DEVICE_NAME tgt;
            ZeroMemory(&tgt, sizeof(tgt));
            tgt.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            tgt.header.size = sizeof(tgt);
            tgt.header.adapterId = paths[i].targetInfo.adapterId;
            tgt.header.id = paths[i].targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&tgt.header) == ERROR_SUCCESS && tgt.monitorFriendlyDeviceName[0]) {
                lstrcpynW(out, tgt.monitorFriendlyDeviceName, (int)out_count);
                break;
            }
        }
    }
    if (paths)
        HeapFree(heap, 0, paths);
    if (modes)
        HeapFree(heap, 0, modes);
}

static BOOL CALLBACK mm_enum_proc(HMONITOR mon, HDC dc, LPRECT rc, LPARAM data)
{
    (void)dc;
    (void)rc;
    (void)data;
    if (s_monitor_count >= RBX_MM_MAX_MONITORS)
        return FALSE;
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, (MONITORINFO *)&mi))
        return TRUE;
    RbxMmMonitor *m = &s_monitors[s_monitor_count++];
    m->handle = mon;
    m->rc = mi.rcMonitor;
    m->primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    lstrcpynW(m->device, mi.szDevice, (int)RBX_MM_COUNT(m->device));
    mm_friendly_name(m->device, m->label, RBX_MM_COUNT(m->label));
    return TRUE;
}

/* Enumerate again and find the chosen monitor by its device name, so a monitor
 * that comes, goes or is reordered keeps the choice. When it is gone, or none
 * was chosen yet, the first monitor that is not this window's own is shown,
 * since watching the monitor the window is on is the case with nothing to do. */
static void mm_refresh_monitors(HWND hwnd)
{
    s_monitor_count = 0;
    EnumDisplayMonitors(NULL, NULL, mm_enum_proc, 0);
    s_selected = -1;
    if (s_selected_device[0]) {
        for (int i = 0; i < s_monitor_count; ++i) {
            if (!lstrcmpiW(s_monitors[i].device, s_selected_device)) {
                s_selected = i;
                break;
            }
        }
    }
    if (s_selected < 0 && s_monitor_count > 0) {
        HMONITOR own = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                            : MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
        s_selected = 0;
        for (int i = 0; i < s_monitor_count; ++i) {
            if (s_monitors[i].handle != own) {
                s_selected = i;
                break;
            }
        }
        /* Held for this run only (not written): a later refresh, after the
         * window has moved, keeps showing the same monitor. */
        lstrcpynW(s_selected_device, s_monitors[s_selected].device, (int)RBX_MM_COUNT(s_selected_device));
    }
}

/* The monitor's own name; without one, its device name less the "\\.\" prefix. */
static const WCHAR *mm_monitor_name(int idx)
{
    if (s_monitors[idx].label[0])
        return s_monitors[idx].label;
    const WCHAR *d = s_monitors[idx].device;
    return wcsncmp(d, L"\\\\.\\", 4) == 0 ? d + 4 : d;
}

static void mm_update_title(HWND hwnd)
{
    WCHAR title[160];
    if (s_selected >= 0)
        wsprintfW(title, L"%s - %d. %s %s", RBX_MM_TITLE, s_selected + 1, mm_monitor_name(s_selected), RBX_MM_HINT);
    else
        wsprintfW(title, L"%s %s", RBX_MM_TITLE, RBX_MM_HINT);
    SetWindowTextW(hwnd, title);
}

/* ---- the monitor's shape (R1.28) ------------------------------------------ */

/* Width and height the frame (caption and borders) adds to the client area, at
 * the window's own scale. */
static void mm_frame_size(HWND hwnd, long *fw, long *fh)
{
    RECT r = {0, 0, 0, 0};
    AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE,
                             (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE), GetDpiForWindow(hwnd));
    *fw = r.right - r.left;
    *fh = r.bottom - r.top;
}

/* A window size brought to the shown monitor's shape: the client area is what
 * keeps the shape, the frame is added on top. Returns FALSE when no monitor is
 * shown. */
static BOOL mm_shape(HWND hwnd, int lead, long *cx, long *cy)
{
    if (s_selected < 0)
        return FALSE;
    const RECT *m = &s_monitors[s_selected].rc;
    long fw, fh;
    mm_frame_size(hwnd, &fw, &fh);
    long cw = *cx - fw, ch = *cy - fh;
    rbx_mm_keep_ratio(m->right - m->left, m->bottom - m->top, lead, RBX_MM_MIN_CW, RBX_MM_MIN_CH, &cw, &ch);
    *cx = cw + fw;
    *cy = ch + fh;
    return TRUE;
}

/* After another monitor is picked: the restored window keeps its width and
 * takes the new shape. A maximized one takes it when it is restored. */
static void mm_apply_shape(HWND hwnd)
{
    if (IsZoomed(hwnd) || IsIconic(hwnd))
        return;
    RECT r;
    GetWindowRect(hwnd, &r);
    long cx = r.right - r.left, cy = r.bottom - r.top;
    if (mm_shape(hwnd, RBX_MM_LEAD_WIDTH, &cx, &cy))
        SetWindowPos(hwnd, NULL, 0, 0, (int)cx, (int)cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void mm_select(HWND hwnd, int idx)
{
    if (idx < 0 || idx >= s_monitor_count)
        return;
    s_selected = idx;
    lstrcpynW(s_selected_device, s_monitors[idx].device, (int)RBX_MM_COUNT(s_selected_device));
    WritePrivateProfileStringW(L"monmon", L"monitor", s_selected_device, s_ini_path);
    mm_update_title(hwnd);
    mm_apply_shape(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ---- settings ------------------------------------------------------------ */

static void mm_init_ini_path(void)
{
    WCHAR dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 32) {
        /* Beside the exe, when there is no profile to write to. */
        n = GetModuleFileNameW(NULL, dir, MAX_PATH);
        WCHAR *slash = wcsrchr(dir, L'\\');
        if (slash)
            *slash = L'\0';
        wsprintfW(s_ini_path, L"%s\\monmon.ini", dir);
        return;
    }
    lstrcatW(dir, L"\\.rubrabox");
    CreateDirectoryW(dir, NULL);
    wsprintfW(s_ini_path, L"%s\\monmon.ini", dir);
}

static void mm_save_place(HWND hwnd)
{
    WINDOWPLACEMENT wp;
    ZeroMemory(&wp, sizeof(wp));
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(hwnd, &wp))
        return;
    WCHAR buf[96];
    RECT r = wp.rcNormalPosition;
    wsprintfW(buf, L"%d,%d,%d,%d", r.left, r.top, r.right - r.left, r.bottom - r.top);
    WritePrivateProfileStringW(L"monmon", L"place", buf, s_ini_path);
    WritePrivateProfileStringW(L"monmon", L"maximized", wp.showCmd == SW_SHOWMAXIMIZED ? L"1" : L"0", s_ini_path);
}

/* The saved place, when it is still on some monitor. */
static BOOL mm_load_place(RECT *out, BOOL *maximized)
{
    WCHAR buf[96];
    GetPrivateProfileStringW(L"monmon", L"place", L"", buf, (DWORD)RBX_MM_COUNT(buf), s_ini_path);
    int v[4] = {0, 0, 0, 0};
    const WCHAR *p = buf;
    for (int i = 0; i < 4; ++i) {
        WCHAR *end = NULL;
        long n = wcstol(p, &end, 10);
        if (end == p)
            return FALSE;
        v[i] = (int)n;
        p = (*end == L',') ? end + 1 : end;
    }
    if (v[2] < 160 || v[3] < 100)
        return FALSE;
    RECT r = {v[0], v[1], v[0] + v[2], v[1] + v[3]};
    if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL))
        return FALSE;
    *out = r;
    *maximized = GetPrivateProfileIntW(L"monmon", L"maximized", 0, s_ini_path) != 0;
    return TRUE;
}

/* ---- geometry ------------------------------------------------------------ */

static RbxMmRect mm_rect(RECT r)
{
    RbxMmRect x = {r.left, r.top, r.right, r.bottom};
    return x;
}

/* Where the preview sits in the client area: the chosen monitor's shape,
 * letterboxed. Painting and both mappings use this one rectangle. */
static BOOL mm_view_rect(HWND hwnd, RbxMmRect *view)
{
    if (s_selected < 0)
        return FALSE;
    RECT client;
    GetClientRect(hwnd, &client);
    RECT mon = s_monitors[s_selected].rc;
    *view = rbx_mm_fit(mm_rect(client), mon.right - mon.left, mon.bottom - mon.top);
    return view->right > view->left && view->bottom > view->top;
}

/* ---- painting ------------------------------------------------------------ */

static void mm_free_buffer(void)
{
    if (s_buffer_dc) {
        SelectObject(s_buffer_dc, s_buffer_old);
        DeleteDC(s_buffer_dc);
        s_buffer_dc = NULL;
    }
    if (s_buffer_bmp) {
        DeleteObject(s_buffer_bmp);
        s_buffer_bmp = NULL;
    }
    s_buffer_w = s_buffer_h = 0;
}

static HDC mm_buffer(HDC hdc, int w, int h)
{
    if (s_buffer_dc && w == s_buffer_w && h == s_buffer_h)
        return s_buffer_dc;
    mm_free_buffer();
    s_buffer_dc = CreateCompatibleDC(hdc);
    s_buffer_bmp = CreateCompatibleBitmap(hdc, w, h);
    if (!s_buffer_dc || !s_buffer_bmp) {
        mm_free_buffer();
        return NULL;
    }
    s_buffer_old = (HBITMAP)SelectObject(s_buffer_dc, s_buffer_bmp);
    s_buffer_w = w;
    s_buffer_h = h;
    return s_buffer_dc;
}

static void mm_line(HDC dc, int x0, int y0, int x1, int y1)
{
    MoveToEx(dc, x0, y0, NULL);
    LineTo(dc, x1, y1);
}

static void mm_paint(HWND hwnd, HDC hdc)
{
    RECT client;
    GetClientRect(hwnd, &client);
    if (client.right <= 0 || client.bottom <= 0)
        return;
    HDC dc = mm_buffer(hdc, client.right, client.bottom);
    if (!dc)
        return;
    FillRect(dc, &client, (HBRUSH)GetStockObject(BLACK_BRUSH));

    RbxMmRect view;
    if (mm_view_rect(hwnd, &view)) {
        RECT mon = s_monitors[s_selected].rc;
        HDC screen = GetDC(NULL);
        if (screen) {
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, NULL);
            StretchBlt(dc, (int)view.left, (int)view.top, (int)(view.right - view.left),
                       (int)(view.bottom - view.top), screen, mon.left, mon.top, mon.right - mon.left,
                       mon.bottom - mon.top, SRCCOPY);
            ReleaseDC(NULL, screen);
        }

        POINT cursor;
        RbxMmPoint at;
        if (GetCursorPos(&cursor) &&
            rbx_mm_screen_to_view(view, mm_rect(mon), (RbxMmPoint){cursor.x, cursor.y}, &at)) {
            COLORREF color = RGB(255, 0, 0);
            if (GetAsyncKeyState(VK_MBUTTON) < 0)
                color = RGB(255, 255, 0);
            else if (GetAsyncKeyState(VK_RBUTTON) < 0)
                color = RGB(0, 0, 255);
            else if (GetAsyncKeyState(VK_LBUTTON) < 0)
                color = RGB(0, 255, 0);
            int len = MulDiv(8, (int)GetDpiForWindow(hwnd), 96);
            int x = (int)at.x, y = (int)at.y;
            HPEN back = CreatePen(PS_SOLID, 3, RGB(0, 0, 0));
            HPEN front = CreatePen(PS_SOLID, 1, color);
            HPEN old = (HPEN)SelectObject(dc, back);
            mm_line(dc, x - len, y, x + len + 1, y);
            mm_line(dc, x, y - len, x, y + len + 1);
            SelectObject(dc, front);
            mm_line(dc, x - len, y, x + len + 1, y);
            mm_line(dc, x, y - len, x, y + len + 1);
            SelectObject(dc, old);
            DeleteObject(back);
            DeleteObject(front);
        }
    }
    BitBlt(hdc, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
}

/* Every paint is a full-source StretchBlt off the screen, so the rate follows
 * who is looking, as in the in-app preview: the pointer on the window, every
 * tick (10 fps); merely open, every other tick; fully covered (five sample
 * points), once a second; minimized, never. */
static void mm_on_timer(HWND hwnd)
{
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        return;
    int cadence = 2;
    POINT pt;
    RECT rc;
    if (GetCursorPos(&pt) && GetWindowRect(hwnd, &rc)) {
        if (PtInRect(&rc, pt)) {
            cadence = 1;
        } else {
            POINT probes[5] = {{rc.left + 8, rc.top + 8},
                               {rc.right - 9, rc.top + 8},
                               {rc.left + 8, rc.bottom - 9},
                               {rc.right - 9, rc.bottom - 9},
                               {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2}};
            BOOL seen = FALSE;
            for (int i = 0; i < 5 && !seen; ++i) {
                HWND hit = WindowFromPoint(probes[i]);
                if (hit == hwnd || (hit && GetAncestor(hit, GA_ROOT) == hwnd))
                    seen = TRUE;
            }
            if (!seen)
                cadence = 10;
        }
    }
    if (++s_preview_tick < cadence)
        return;
    s_preview_tick = 0;
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ---- the click ----------------------------------------------------------- */

static DWORD mm_button_flag(UINT msg)
{
    switch (msg) {
    case WM_LBUTTONDOWN:
        return MOUSEEVENTF_LEFTDOWN;
    case WM_RBUTTONDOWN:
        return MOUSEEVENTF_RIGHTDOWN;
    case WM_MBUTTONDOWN:
        return MOUSEEVENTF_MIDDLEDOWN;
    case WM_LBUTTONUP:
        return MOUSEEVENTF_LEFTUP;
    case WM_RBUTTONUP:
        return MOUSEEVENTF_RIGHTUP;
    case WM_MBUTTONUP:
        return MOUSEEVENTF_MIDDLEUP;
    }
    return 0;
}

static DWORD mm_up_of(UINT down_msg)
{
    return mm_button_flag(down_msg + 1); /* WM_xBUTTONUP follows WM_xBUTTONDOWN */
}

/* The in-app rule: nothing when this window is on the monitor shown; else the
 * pointer goes to the same place there and the button is pressed (or let go)
 * on it. A press first lets go of the real one, which this window holds. */
static void mm_forward_click(HWND hwnd, UINT msg, LPARAM l_param)
{
    if (s_selected < 0)
        return;
    if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) == s_monitors[s_selected].handle)
        return;
    RbxMmRect view;
    RbxMmPoint target;
    if (!mm_view_rect(hwnd, &view) ||
        !rbx_mm_view_to_screen(view, mm_rect(s_monitors[s_selected].rc),
                               (RbxMmPoint){GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)}, &target))
        return;
    BOOL down = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN);
    INPUT inputs[2];
    ZeroMemory(inputs, sizeof(inputs));
    UINT n = 0;
    if (down) {
        inputs[n].type = INPUT_MOUSE;
        inputs[n++].mi.dwFlags = mm_up_of(msg);
    }
    inputs[n].type = INPUT_MOUSE;
    inputs[n++].mi.dwFlags = mm_button_flag(msg);
    SetCursorPos((int)target.x, (int)target.y);
    SendInput(n, inputs, sizeof(INPUT));
}

/* ---- the title bar's menu ------------------------------------------------ */

static void mm_show_menu(HWND hwnd, int x, int y)
{
    mm_refresh_monitors(hwnd);
    mm_update_title(hwnd);
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    HMONITOR own = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    for (int i = 0; i < s_monitor_count; ++i) {
        WCHAR text[160];
        const RbxMmMonitor *m = &s_monitors[i];
        wsprintfW(text, L"&%d. %s\t%d x %d%s%s", i + 1, mm_monitor_name(i), (int)(m->rc.right - m->rc.left),
                  (int)(m->rc.bottom - m->rc.top), m->primary ? L", primary" : L"",
                  m->handle == own ? L", this window" : L"");
        AppendMenuW(menu, MF_STRING, (UINT_PTR)(RBX_MM_CMD_MONITOR + i), text);
    }
    if (s_selected >= 0)
        CheckMenuRadioItem(menu, RBX_MM_CMD_MONITOR, (UINT)(RBX_MM_CMD_MONITOR + s_monitor_count - 1),
                           (UINT)(RBX_MM_CMD_MONITOR + s_selected), MF_BYCOMMAND);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    BOOL topmost = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    AppendMenuW(menu, MF_STRING | (topmost ? MF_CHECKED : MF_UNCHECKED), RBX_MM_CMD_TOPMOST, L"Always on &Top");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, RBX_MM_CMD_EXIT, L"E&xit");
    SetForegroundWindow(hwnd);
    UINT cmd = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, x, y, 0, hwnd, NULL);
    DestroyMenu(menu);
    if (cmd == RBX_MM_CMD_EXIT) {
        DestroyWindow(hwnd);
    } else if (cmd == RBX_MM_CMD_TOPMOST) {
        SetWindowPos(hwnd, topmost ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        WritePrivateProfileStringW(L"monmon", L"topmost", topmost ? L"0" : L"1", s_ini_path);
    }
    else if (cmd >= RBX_MM_CMD_MONITOR && cmd < (UINT)(RBX_MM_CMD_MONITOR + s_monitor_count))
        mm_select(hwnd, (int)(cmd - RBX_MM_CMD_MONITOR));
}

/* ---- the window ---------------------------------------------------------- */

static LRESULT CALLBACK mm_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    switch (msg) {
    case WM_CREATE:
        mm_refresh_monitors(hwnd);
        mm_update_title(hwnd);
        SetTimer(hwnd, RBX_MM_TIMER_REFRESH, 100, NULL);
        return 0;
    case WM_MOUSEACTIVATE:
        /* A click on the preview is meant for the other monitor: this window
         * does not take the focus for it, as the in-app preview never did.
         * The title bar and the buttons behave as in any window. */
        if (LOWORD(l_param) == HTCLIENT)
            return MA_NOACTIVATE;
        break;
    case WM_CONTEXTMENU: {
        /* The title bar's right-click (and Shift+F10 / the menu key) opens this
         * tool's menu; Alt+Space and the icon keep the system menu. */
        if ((HWND)w_param != hwnd)
            break;
        int x = GET_X_LPARAM(l_param), y = GET_Y_LPARAM(l_param);
        if (l_param == -1) {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            x = rc.left + GetSystemMetrics(SM_CXSIZEFRAME) * 2;
            y = rc.top + GetSystemMetrics(SM_CYCAPTION) + GetSystemMetrics(SM_CYSIZEFRAME);
        } else if (SendMessageW(hwnd, WM_NCHITTEST, 0, l_param) != HTCAPTION) {
            break;
        }
        mm_show_menu(hwnd, x, y);
        return 0;
    }
    case WM_TIMER:
        if (w_param == RBX_MM_TIMER_REFRESH)
            mm_on_timer(hwnd);
        return 0;
    case WM_DISPLAYCHANGE:
        mm_refresh_monitors(hwnd);
        mm_update_title(hwnd);
        mm_apply_shape(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)l_param;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        /* Below the shape's own minimum, so the two never pull apart. */
        MINMAXINFO *mmi = (MINMAXINFO *)l_param;
        long fw, fh;
        mm_frame_size(hwnd, &fw, &fh);
        mmi->ptMinTrackSize.x = (LONG)(fw + RBX_MM_MIN_CW / 2);
        mmi->ptMinTrackSize.y = (LONG)(fh + RBX_MM_MIN_CH / 2);
        return 0;
    }
    case WM_SIZING: {
        /* A drag keeps the shape: the dragged edge leads, the opposite edges
         * stay where they are. */
        RECT *r = (RECT *)l_param;
        long cx = r->right - r->left, cy = r->bottom - r->top;
        int lead = (w_param == WMSZ_TOP || w_param == WMSZ_BOTTOM) ? RBX_MM_LEAD_HEIGHT : RBX_MM_LEAD_WIDTH;
        if (!mm_shape(hwnd, lead, &cx, &cy))
            break;
        if (w_param == WMSZ_LEFT || w_param == WMSZ_TOPLEFT || w_param == WMSZ_BOTTOMLEFT)
            r->left = r->right - (LONG)cx;
        else
            r->right = r->left + (LONG)cx;
        if (w_param == WMSZ_TOP || w_param == WMSZ_TOPLEFT || w_param == WMSZ_TOPRIGHT)
            r->top = r->bottom - (LONG)cy;
        else
            r->bottom = r->top + (LONG)cy;
        return TRUE;
    }
    case WM_WINDOWPOSCHANGING: {
        /* Every other size the restored window is given (Win+Arrow snapping,
         * a drag to a screen edge, a scale change, another program) is brought
         * to the shape too: the largest that fits, centred where it was meant
         * to go. A maximized window fills the screen, letterboxed. */
        WINDOWPOS *wp = (WINDOWPOS *)l_param;
        if ((wp->flags & SWP_NOSIZE) || (GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_MAXIMIZE | WS_MINIMIZE)))
            break;
        long cx = wp->cx, cy = wp->cy;
        if (!mm_shape(hwnd, RBX_MM_LEAD_FIT, &cx, &cy) || (cx == wp->cx && cy == wp->cy))
            break;
        if (!(wp->flags & SWP_NOMOVE)) {
            wp->x += (int)((wp->cx - cx) / 2);
            wp->y += (int)((wp->cy - cy) / 2);
        }
        wp->cx = (int)cx;
        wp->cy = (int)cy;
        break;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        mm_paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        mm_forward_click(hwnd, msg, l_param);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, RBX_MM_TIMER_REFRESH);
        mm_save_place(hwnd);
        mm_free_buffer();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, PWSTR cmd_line, int show)
{
    (void)prev;
    (void)cmd_line;
    mm_init_ini_path();
    GetPrivateProfileStringW(L"monmon", L"monitor", L"", s_selected_device, (DWORD)RBX_MM_COUNT(s_selected_device),
                             s_ini_path);
    BOOL saved_device = s_selected_device[0] != L'\0';

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = mm_wnd_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = RBX_MM_CLASS;
    if (!RegisterClassExW(&wc))
        return 1;

    /* 640 x 400 at the pointer's monitor's scale, in the middle of it; then
     * the saved place, if it is still on some monitor. The place is saved and
     * restored as a WINDOWPLACEMENT (work-area coordinates) on both sides. */
    POINT pt;
    GetCursorPos(&pt);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY), &mi);
    UINT dpi = 96;
    HDC screen = GetDC(NULL);
    if (screen) {
        dpi = (UINT)GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(NULL, screen);
    }
    int w = MulDiv(640, (int)dpi, 96);
    int h = MulDiv(400, (int)dpi, 96);
    RECT work = mi.rcWork;
    int x = work.left + ((work.right - work.left) - w) / 2;
    int y = work.top + ((work.bottom - work.top) - h) / 2;

    HWND hwnd = CreateWindowExW(0, RBX_MM_CLASS, RBX_MM_TITLE, WS_OVERLAPPEDWINDOW, x, y, w, h, NULL, NULL,
                                instance, NULL);
    if (!hwnd)
        return 1;

    RECT place;
    BOOL maximized = FALSE;
    if (mm_load_place(&place, &maximized)) {
        WINDOWPLACEMENT wp;
        ZeroMemory(&wp, sizeof(wp));
        wp.length = sizeof(wp);
        GetWindowPlacement(hwnd, &wp);
        wp.rcNormalPosition = place;
        wp.showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        if (show == SW_SHOWMINIMIZED || show == SW_SHOWMINNOACTIVE || show == SW_MINIMIZE)
            wp.showCmd = (UINT)show;
        SetWindowPlacement(hwnd, &wp);
    } else {
        ShowWindow(hwnd, show);
    }
    UpdateWindow(hwnd);
    /* The monitor first shown is chosen against where the window now is,
     * unless one was saved. */
    if (!saved_device)
        s_selected_device[0] = L'\0';
    mm_refresh_monitors(hwnd);
    mm_update_title(hwnd);
    mm_apply_shape(hwnd);
    if (GetPrivateProfileIntW(L"monmon", L"topmost", 0, s_ini_path))
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
