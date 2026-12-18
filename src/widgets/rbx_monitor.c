#include "rbx_monitor.h"
#include "../rbx_utils.h"
#include "../rbx_config.h"
#include "../rbx_globals.h"
#include "../monmon_calc.h"

static void close_monitor_window(int idx)
{
    if (idx < 0 || idx >= rbx_g_monitor_count) {
        return;
    }

    rbx_g_monitors[idx].active = FALSE;
    if (rbx_g_monitors[idx].hwnd && IsWindow(rbx_g_monitors[idx].hwnd)) {
        DestroyWindow(rbx_g_monitors[idx].hwnd);
    }
    rbx_g_monitors[idx].hwnd = NULL;
}

/* Persist preview geometry under the display device name so a re-enumeration
 * that reorders monitors keeps geometry attached to the right display. */
static void monitor_geometry_key(int idx, const WCHAR *suffix, WCHAR *out, size_t out_count)
{
    WCHAR sanitized[64];
    size_t si = 0;
    const WCHAR *name = rbx_g_monitors[idx].name;

    for (size_t i = 0; name[i] && si + 1 < RBX_ARRAYSIZE(sanitized); ++i) {
        if (iswalnum((wint_t)name[i])) {
            sanitized[si++] = name[i];
        }
    }
    sanitized[si] = L'\0';
    if (si == 0) {
        StringCchPrintfW(sanitized, RBX_ARRAYSIZE(sanitized), L"monitor%d", idx + 1);
    }
    StringCchPrintfW(out, out_count, L"%ls_%ls", sanitized, suffix);
}

static BOOL open_monitor_window(int idx)
{
    if (idx < 0 || idx >= rbx_g_monitor_count) {
        return FALSE;
    }

    if (rbx_g_monitors[idx].hwnd && IsWindow(rbx_g_monitors[idx].hwnd)) {
        ShowWindow(rbx_g_monitors[idx].hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(rbx_g_monitors[idx].hwnd);
        return TRUE;
    }

    rbx_g_monitors[idx].active = TRUE;

    int x, y, w, h;
    RECT m_rc = rbx_g_monitors[idx].rcMonitor;
    int mw = m_rc.right - m_rc.left;
    int mh = m_rc.bottom - m_rc.top;

    int def_w = 640;
    int def_h = (mw > 0) ? (def_w * mh / mw) : 480;

    WCHAR key_x[96], key_y[96], key_w[96], key_h[96];
    WCHAR legacy_key[64];
    monitor_geometry_key(idx, L"x", key_x, RBX_ARRAYSIZE(key_x));
    monitor_geometry_key(idx, L"y", key_y, RBX_ARRAYSIZE(key_y));
    monitor_geometry_key(idx, L"w", key_w, RBX_ARRAYSIZE(key_w));
    monitor_geometry_key(idx, L"h", key_h, RBX_ARRAYSIZE(key_h));

    /* Old index-based keys serve as the default so existing settings migrate. */
    StringCchPrintfW(legacy_key, RBX_ARRAYSIZE(legacy_key), L"monitor%d_x", idx + 1);
    int legacy_x = (int)GetPrivateProfileIntW(L"monitor", legacy_key, 100, rbx_g_config_path);
    StringCchPrintfW(legacy_key, RBX_ARRAYSIZE(legacy_key), L"monitor%d_y", idx + 1);
    int legacy_y = (int)GetPrivateProfileIntW(L"monitor", legacy_key, 100, rbx_g_config_path);
    StringCchPrintfW(legacy_key, RBX_ARRAYSIZE(legacy_key), L"monitor%d_w", idx + 1);
    int legacy_w = (int)GetPrivateProfileIntW(L"monitor", legacy_key, def_w, rbx_g_config_path);
    StringCchPrintfW(legacy_key, RBX_ARRAYSIZE(legacy_key), L"monitor%d_h", idx + 1);
    int legacy_h = (int)GetPrivateProfileIntW(L"monitor", legacy_key, def_h, rbx_g_config_path);

    x = (int)GetPrivateProfileIntW(L"monitor", key_x, legacy_x, rbx_g_config_path);
    y = (int)GetPrivateProfileIntW(L"monitor", key_y, legacy_y, rbx_g_config_path);
    w = (int)GetPrivateProfileIntW(L"monitor", key_w, legacy_w, rbx_g_config_path);
    h = (int)GetPrivateProfileIntW(L"monitor", key_h, legacy_h, rbx_g_config_path);

    /* Shown to the reader, so it carries the monitor's own name; saved geometry
     * still hangs on the GDI device name above. */
    WCHAR *caption = rbx_g_monitors[idx].label[0] ? rbx_g_monitors[idx].label : rbx_g_monitors[idx].name;

    /* An ordinary caption with the three buttons, as the document windows
     * (R1.27): minimize, maximize (the whole monitor) and restore, close. It
     * stays on top, as it always has, and has a taskbar button so a minimized
     * preview can be brought back. The default size above is the preview's;
     * the frame is added to it here, only when nothing was saved. */
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME | WS_CLIPCHILDREN;
    DWORD ex_style = WS_EX_TOPMOST | WS_EX_APPWINDOW;
    if (w == def_w && h == def_h) {
        RECT frame = {0, 0, def_w, def_h};
        AdjustWindowRectEx(&frame, style, FALSE, ex_style);
        w = frame.right - frame.left;
        h = frame.bottom - frame.top;
    }

    HWND mwnd = CreateWindowExW(ex_style, RBX_CLASS_MONITOR, caption, style | WS_VISIBLE, x, y, w, h, NULL, NULL,
                                GetModuleHandle(NULL), NULL);

    if (mwnd) {
        apply_dwm_attributes(mwnd);
        rbx_g_monitors[idx].hwnd = mwnd;
        return TRUE;
    }

    rbx_g_monitors[idx].active = FALSE;
    return FALSE;
}

void toggle_monitor_window(int idx)
{
    if (idx < 0 || idx >= rbx_g_monitor_count) {
        return;
    }

    if (rbx_g_monitors[idx].active && rbx_g_monitors[idx].hwnd && IsWindow(rbx_g_monitors[idx].hwnd)) {
        close_monitor_window(idx);
    } else {
        open_monitor_window(idx);
    }
}

static RbxMmRect monitor_mm_rect(RECT r)
{
    RbxMmRect x = {r.left, r.top, r.right, r.bottom};
    return x;
}

/* Where the preview sits in the client area: the monitor's shape, letterboxed
 * (a maximized window is seldom the monitor's shape). Painting and both
 * mappings use this one rectangle. */
static BOOL monitor_view_rect(HWND hwnd, int monitor_idx, RbxMmRect *view)
{
    if (monitor_idx < 0 || monitor_idx >= rbx_g_monitor_count)
        return FALSE;
    RECT rc;
    GetClientRect(hwnd, &rc);
    RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
    *view = rbx_mm_fit(monitor_mm_rect(rc), m_rc.right - m_rc.left, m_rc.bottom - m_rc.top);
    return view->right > view->left && view->bottom > view->top;
}

static BOOL monitor_pt_to_screen_pt(HWND hwnd, int monitor_idx, POINT client_pt, POINT *out_screen_pt)
{
    RbxMmRect view;
    RbxMmPoint in = {client_pt.x, client_pt.y}, out;
    if (!monitor_view_rect(hwnd, monitor_idx, &view) ||
        !rbx_mm_view_to_screen(view, monitor_mm_rect(rbx_g_monitors[monitor_idx].rcMonitor), in, &out))
        return FALSE;
    out_screen_pt->x = (LONG)out.x;
    out_screen_pt->y = (LONG)out.y;
    return TRUE;
}

static BOOL screen_pt_to_monitor_pt(HWND hwnd, int monitor_idx, POINT screen_pt, POINT *out_client_pt)
{
    RbxMmRect view;
    RbxMmPoint in = {screen_pt.x, screen_pt.y}, out;
    if (!monitor_view_rect(hwnd, monitor_idx, &view) ||
        !rbx_mm_screen_to_view(view, monitor_mm_rect(rbx_g_monitors[monitor_idx].rcMonitor), in, &out))
        return FALSE;
    out_client_pt->x = (LONG)out.x;
    out_client_pt->y = (LONG)out.y;
    return TRUE;
}

LRESULT CALLBACK monitor_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    int monitor_idx = -1;
    for (int i = 0; i < rbx_g_monitor_count; ++i) {
        if (rbx_g_monitors[i].hwnd == hwnd) {
            monitor_idx = i;
            break;
        }
    }

    switch (msg) {
    case WM_MOUSEACTIVATE:
        /* A click on the preview is meant for the other monitor and does not
         * take the focus; the caption and its buttons behave as in any window. */
        if (LOWORD(l_param) == HTCLIENT)
            return MA_NOACTIVATE;
        break;
    case WM_CREATE: {
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetTimer(hwnd, RBX_TIMER_MONITOR_REFRESH, 100, NULL);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DPICHANGED:
        /* Scale ownership stays with the floater/taskbox pair; just take the size. */
        rbx_apply_dpi_suggested_rect(hwnd, l_param);
        return 0;
    case WM_TIMER: {
        if (w_param == RBX_TIMER_MONITOR_REFRESH) {
            if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
                /* Every paint is a full-source StretchBlt off the screen DC, so
                 * the rate is matched to who is looking. The pointer on the
                 * preview means it is being used to drive the other monitor:
                 * every tick (10 fps). Merely open: every other tick (5 fps),
                 * which the eye forgives on a thumbnail. Fully covered by other
                 * windows - checked at five sample points, cheap against the
                 * cost of one wasted capture - it idles at one paint a second,
                 * because IsWindowVisible only says the style bit is set. */
                int cadence = 2;
                POINT pt;
                RECT rc;
                if (GetCursorPos(&pt) && GetWindowRect(hwnd, &rc)) {
                    if (PtInRect(&rc, pt)) {
                        cadence = 1;
                    } else {
                        POINT probes[5] = {{rc.left + 4, rc.top + 4},
                                           {rc.right - 5, rc.top + 4},
                                           {rc.left + 4, rc.bottom - 5},
                                           {rc.right - 5, rc.bottom - 5},
                                           {(rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2}};
                        BOOL any_visible = FALSE;
                        for (int i = 0; i < 5 && !any_visible; ++i) {
                            HWND hit = WindowFromPoint(probes[i]);
                            if (hit == hwnd || (hit && GetAncestor(hit, GA_ROOT) == hwnd))
                                any_visible = TRUE;
                        }
                        if (!any_visible)
                            cadence = 10;
                    }
                }
                if (monitor_idx >= 0 && ++rbx_g_monitors[monitor_idx].preview_tick < cadence)
                    return 0;
                if (monitor_idx >= 0)
                    rbx_g_monitors[monitor_idx].preview_tick = 0;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);

        if (rc.right > 0 && rc.bottom > 0) {
            RbxPaintBuffer paint_buffer;
            if (!rbx_paint_buffer_begin(hdc, rc.right, rc.bottom, &paint_buffer)) {
                EndPaint(hwnd, &ps);
                return 0;
            }
            HDC mem_dc = paint_buffer.dc;
            /* The letterbox round the preview is black, as the monitor's own
             * edge would be. */
            FillRect(mem_dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));

            double ws = rbx_window_scale(hwnd);
            RbxMmRect view;
            if (monitor_idx >= 0 && rbx_g_monitors[monitor_idx].active &&
                monitor_view_rect(hwnd, monitor_idx, &view)) {
                RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
                int mw = m_rc.right - m_rc.left;
                int mh = m_rc.bottom - m_rc.top;

                HDC hdc_screen = GetDC(NULL);
                if (hdc_screen) {
                    SetStretchBltMode(mem_dc, HALFTONE);
                    SetBrushOrgEx(mem_dc, 0, 0, NULL);
                    StretchBlt(mem_dc, (int)view.left, (int)view.top, (int)(view.right - view.left),
                               (int)(view.bottom - view.top), hdc_screen, m_rc.left, m_rc.top, mw, mh, SRCCOPY);
                    ReleaseDC(NULL, hdc_screen);
                }

                /* Draw cursor if needed */
                POINT cursor_pt;
                if (GetCursorPos(&cursor_pt)) {
                    POINT client_pt;
                    if (screen_pt_to_monitor_pt(hwnd, monitor_idx, cursor_pt, &client_pt)) {
                        COLORREF fill_color = RGB(255, 0, 0); /* red by default */
                        if (GetAsyncKeyState(VK_MBUTTON) < 0)
                            fill_color = RGB(255, 255, 0); /* yellow */
                        else if (GetAsyncKeyState(VK_RBUTTON) < 0)
                            fill_color = RGB(0, 0, 255); /* blue */
                        else if (GetAsyncKeyState(VK_LBUTTON) < 0)
                            fill_color = RGB(0, 255, 0); /* green */

                        int len = SCW(ws, 8);
                        /* Draw cached crosshair pens (black backing + live color core). */
                        HPEN hPenBg = rbx_cached_pen(3, RGB(0, 0, 0));
                        HPEN restore_pen = NULL;
                        if (hPenBg) {
                            restore_pen = (HPEN)SelectObject(mem_dc, hPenBg);
                            MoveToEx(mem_dc, client_pt.x - len, client_pt.y, NULL);
                            LineTo(mem_dc, client_pt.x + len + 1, client_pt.y);
                            MoveToEx(mem_dc, client_pt.x, client_pt.y - len, NULL);
                            LineTo(mem_dc, client_pt.x, client_pt.y + len + 1);
                        }

                        HPEN hPenFg = rbx_cached_pen(1, fill_color);
                        if (hPenFg) {
                            HPEN old_pen = (HPEN)SelectObject(mem_dc, hPenFg);
                            if (!restore_pen)
                                restore_pen = old_pen;
                            MoveToEx(mem_dc, client_pt.x - len, client_pt.y, NULL);
                            LineTo(mem_dc, client_pt.x + len + 1, client_pt.y);
                            MoveToEx(mem_dc, client_pt.x, client_pt.y - len, NULL);
                            LineTo(mem_dc, client_pt.x, client_pt.y + len + 1);
                        }

                        if (restore_pen)
                            SelectObject(mem_dc, restore_pen);
                    }
                }
            }

            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem_dc, 0, 0, SRCCOPY);

            rbx_paint_buffer_end(&paint_buffer);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        HMONITOR my_phys_mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (monitor_idx >= 0 && my_phys_mon == rbx_g_monitors[monitor_idx].hMonitor) {
            return 0;
        }

        POINT pt = {GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)};
        POINT screen_pt;
        if (monitor_pt_to_screen_pt(hwnd, monitor_idx, pt, &screen_pt)) {
            INPUT inputs[2] = {0};

            inputs[0].type = INPUT_MOUSE;
            if (msg == WM_LBUTTONDOWN)
                inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            else if (msg == WM_RBUTTONDOWN)
                inputs[0].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
            else if (msg == WM_MBUTTONDOWN)
                inputs[0].mi.dwFlags = MOUSEEVENTF_MIDDLEUP;

            SetCursorPos(screen_pt.x, screen_pt.y);

            inputs[1].type = INPUT_MOUSE;
            if (msg == WM_LBUTTONDOWN)
                inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            else if (msg == WM_RBUTTONDOWN)
                inputs[1].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
            else if (msg == WM_MBUTTONDOWN)
                inputs[1].mi.dwFlags = MOUSEEVENTF_MIDDLEDOWN;

            SendInput(2, inputs, sizeof(INPUT));
        }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        HMONITOR my_phys_mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (monitor_idx >= 0 && my_phys_mon == rbx_g_monitors[monitor_idx].hMonitor) {
            return 0;
        }

        POINT pt = {GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)};
        POINT screen_pt;
        if (monitor_pt_to_screen_pt(hwnd, monitor_idx, pt, &screen_pt)) {
            INPUT inputs[1] = {0};
            inputs[0].type = INPUT_MOUSE;
            if (msg == WM_LBUTTONUP)
                inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            else if (msg == WM_RBUTTONUP)
                inputs[0].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
            else if (msg == WM_MBUTTONUP)
                inputs[0].mi.dwFlags = MOUSEEVENTF_MIDDLEUP;

            SetCursorPos(screen_pt.x, screen_pt.y);
            SendInput(1, inputs, sizeof(INPUT));
        }
        return 0;
    }
    case WM_CLOSE: {
        if (monitor_idx >= 0) {
            close_monitor_window(monitor_idx);
        } else {
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_DESTROY:
        return 0;
    case WM_SIZING: {
        /* The restored window keeps the monitor's shape in its client area;
         * the frame (caption and borders) is added on top of that. */
        if (monitor_idx >= 0) {
            RECT *prc = (RECT *)l_param;
            RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
            int mw = m_rc.right - m_rc.left;
            int mh = m_rc.bottom - m_rc.top;
            RECT wr, cr;
            if (mh > 0 && mw > 0 && GetWindowRect(hwnd, &wr) && GetClientRect(hwnd, &cr)) {
                int fw = (wr.right - wr.left) - cr.right;
                int fh = (wr.bottom - wr.top) - cr.bottom;
                int cw = (prc->right - prc->left) - fw;
                int ch = (prc->bottom - prc->top) - fh;

                switch (w_param) {
                case WMSZ_TOP:
                case WMSZ_BOTTOM:
                    prc->right = prc->left + fw + (ch * mw) / mh;
                    break;
                default:
                    /* Sides and corners: the width leads. */
                    prc->bottom = prc->top + fh + (cw * mh) / mw;
                    break;
                }
            }
            return TRUE;
        }
        break;
    }
    case WM_EXITSIZEMOVE: {
        /* The restored place is the one kept; a maximized window is not saved. */
        if (monitor_idx >= 0 && !IsZoomed(hwnd) && !IsIconic(hwnd)) {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            WCHAR key_x[96], key_y[96], key_w[96], key_h[96];
            monitor_geometry_key(monitor_idx, L"x", key_x, RBX_ARRAYSIZE(key_x));
            monitor_geometry_key(monitor_idx, L"y", key_y, RBX_ARRAYSIZE(key_y));
            monitor_geometry_key(monitor_idx, L"w", key_w, RBX_ARRAYSIZE(key_w));
            monitor_geometry_key(monitor_idx, L"h", key_h, RBX_ARRAYSIZE(key_h));

            WCHAR buf[32];
            rbx_wsprintf(buf, 32, L"%d", rc.left);
            WritePrivateProfileStringW(L"monitor", key_x, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", rc.top);
            WritePrivateProfileStringW(L"monitor", key_y, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", rc.right - rc.left);
            WritePrivateProfileStringW(L"monitor", key_w, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", rc.bottom - rc.top);
            WritePrivateProfileStringW(L"monitor", key_h, buf, rbx_g_config_path);
        }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}
