#include "rbx_monitor.h"
#include "../rbx_utils.h"
#include "../rbx_config.h"
#include "../rbx_globals.h"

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

    HWND mwnd =
        CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, RBX_CLASS_MONITOR, caption,
                        WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, x, y, w, h, NULL, NULL, GetModuleHandle(NULL), NULL);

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

static LRESULT CALLBACK monitor_edit_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param, UINT_PTR uid,
                                                   DWORD_PTR dw_ref)
{
    if (rbx_readonly_edit_common(hwnd, msg, w_param)) {
        return 0;
    }
    switch (msg) {
    case WM_LBUTTONDOWN:
        SendMessageW(GetParent(hwnd), WM_SYSCOMMAND, SC_MOVE | 0x0002, 0);
        return 0;
    case WM_RBUTTONDOWN:
        PostMessageW(GetParent(hwnd), WM_CLOSE, 0, 0);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, w_param, l_param);
}

static BOOL monitor_pt_to_screen_pt(HWND hwnd, int monitor_idx, POINT client_pt, POINT *out_screen_pt, BOOL allow_out)
{
    if (monitor_idx < 0 || monitor_idx >= rbx_g_monitor_count)
        return FALSE;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int border = rbx_box_band();
    int edit_height = 0;
    HWND edit_wnd = GetDlgItem(hwnd, 104);
    if (edit_wnd) {
        RECT erc;
        GetWindowRect(edit_wnd, &erc);
        edit_height = erc.bottom - erc.top;
    }
    int preview_top = border + edit_height;
    int preview_left = border;
    int preview_right = rc.right - border;
    int preview_bottom = rc.bottom - border;

    if (!allow_out && (client_pt.x < preview_left || client_pt.x > preview_right || client_pt.y < preview_top ||
                       client_pt.y > preview_bottom)) {
        return FALSE;
    }

    int pw = preview_right - preview_left;
    int ph = preview_bottom - preview_top;
    if (pw <= 0 || ph <= 0)
        return FALSE;

    RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
    int mw = m_rc.right - m_rc.left;
    int mh = m_rc.bottom - m_rc.top;

    double rx = (double)(client_pt.x - preview_left) / pw;
    double ry = (double)(client_pt.y - preview_top) / ph;

    out_screen_pt->x = m_rc.left + (int)(rx * mw);
    out_screen_pt->y = m_rc.top + (int)(ry * mh);
    return TRUE;
}

static BOOL screen_pt_to_monitor_pt(HWND hwnd, int monitor_idx, POINT screen_pt, POINT *out_client_pt)
{
    if (monitor_idx < 0 || monitor_idx >= rbx_g_monitor_count)
        return FALSE;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int border = rbx_box_band();
    int edit_height = 0;
    HWND edit_wnd = GetDlgItem(hwnd, 104);
    if (edit_wnd) {
        RECT erc;
        GetWindowRect(edit_wnd, &erc);
        edit_height = erc.bottom - erc.top;
    }
    int preview_top = border + edit_height;
    int preview_left = border;
    int preview_right = rc.right - border;
    int preview_bottom = rc.bottom - border;

    int pw = preview_right - preview_left;
    int ph = preview_bottom - preview_top;
    if (pw <= 0 || ph <= 0)
        return FALSE;

    RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
    int mw = m_rc.right - m_rc.left;
    int mh = m_rc.bottom - m_rc.top;
    if (mw <= 0 || mh <= 0)
        return FALSE;

    double rx = (double)(screen_pt.x - m_rc.left) / mw;
    double ry = (double)(screen_pt.y - m_rc.top) / mh;

    if (rx < 0.0 || rx > 1.0 || ry < 0.0 || ry > 1.0)
        return FALSE;

    out_client_pt->x = preview_left + (int)(rx * pw);
    out_client_pt->y = preview_top + (int)(ry * ph);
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
        return MA_NOACTIVATE;
    case WM_CREATE: {
        LPCREATESTRUCTW pcs = (LPCREATESTRUCTW)l_param;
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (!rbx_g_main_font) {
            rbx_g_main_font = CreateFontW(rbx_g_edit_font_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                         DEFAULT_PITCH | FF_SWISS, rbx_g_font_name);
            if (!rbx_g_main_font)
                rbx_g_main_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        }
        HWND edit_wnd =
            CreateWindowExW(0, L"EDIT", pcs->lpszName, WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL | ES_READONLY,
                            0, 0, 0, 0, hwnd, (HMENU)104, GetModuleHandle(NULL), NULL);
        if (edit_wnd) {
            SendMessageW(edit_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
            SetWindowSubclass(edit_wnd, monitor_edit_subclass_proc, 1, 0);
            disable_window_ime(edit_wnd);
        }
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
    case WM_SIZE: {
        HWND edit_wnd = GetDlgItem(hwnd, 104);
        if (!rbx_g_main_font) {
            rbx_g_main_font = CreateFontW(rbx_g_edit_font_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                         DEFAULT_PITCH | FF_SWISS, rbx_g_font_name);
            if (!rbx_g_main_font)
                rbx_g_main_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        }
        if (edit_wnd && rbx_g_main_font) {
            double ws = rbx_window_scale(hwnd);
            int border = rbx_box_band();
            int w = (int)LOWORD(l_param) - border * 2;

            int edit_height = rbx_measure_edit_height(edit_wnd, rbx_g_main_font, ws);

            MoveWindow(edit_wnd, border, border, w, edit_height, TRUE);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        return rbx_on_ctlcolor_edit((HDC)w_param);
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
            /* A filled box, as the taskbox (N-D6): the band round the preview
             * is this fill, with the brackets on its corners. */
            HBRUSH fill = rbx_cached_solid_brush(RBX_COLOR_BG_DEFAULT);
            if (fill)
                FillRect(mem_dc, &rc, fill);

            double ws = rbx_window_scale(hwnd);
            int border = rbx_box_band();
            int edit_height = 0;
            HWND edit_wnd = GetDlgItem(hwnd, 104);
            if (edit_wnd) {
                RECT erc;
                GetWindowRect(edit_wnd, &erc);
                edit_height = erc.bottom - erc.top;
            }

            if (monitor_idx >= 0 && rbx_g_monitors[monitor_idx].active) {
                RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
                int mw = m_rc.right - m_rc.left;
                int mh = m_rc.bottom - m_rc.top;

                HDC hdc_screen = GetDC(NULL);
                if (hdc_screen) {
                    SetStretchBltMode(mem_dc, HALFTONE);
                    /* Draw preview area below the edit box + border */
                    int preview_top = border + edit_height;
                    StretchBlt(mem_dc, border, preview_top, rc.right - 2 * border, rc.bottom - preview_top - border,
                               hdc_screen, m_rc.left, m_rc.top, mw, mh, SRCCOPY);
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

            /* Draw border like taskbox/floater */
            HWND fg = GetForegroundWindow();
            BOOL is_focused = (fg == hwnd || IsChild(hwnd, fg));
            rbx_paint_box_frame(mem_dc, &rc, border, is_focused); /* N-D6, as the taskbox */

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
        if (monitor_pt_to_screen_pt(hwnd, monitor_idx, pt, &screen_pt, FALSE)) {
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
        if (monitor_pt_to_screen_pt(hwnd, monitor_idx, pt, &screen_pt, FALSE)) {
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
    case WM_NCHITTEST: {
        POINT pt;
        pt.x = GET_X_LPARAM(l_param);
        pt.y = GET_Y_LPARAM(l_param);
        RECT rc;
        GetWindowRect(hwnd, &rc);
        double ws = rbx_window_scale(hwnd);
        int border = SCW(ws, 8);
        if (pt.x < rc.left + border && pt.y < rc.top + border)
            return HTTOPLEFT;
        if (pt.x >= rc.right - border && pt.y < rc.top + border)
            return HTTOPRIGHT;
        if (pt.x < rc.left + border && pt.y >= rc.bottom - border)
            return HTBOTTOMLEFT;
        if (pt.x >= rc.right - border && pt.y >= rc.bottom - border)
            return HTBOTTOMRIGHT;
        if (pt.x < rc.left + border)
            return HTLEFT;
        if (pt.x >= rc.right - border)
            return HTRIGHT;
        if (pt.y < rc.top + border)
            return HTTOP;
        if (pt.y >= rc.bottom - border)
            return HTBOTTOM;

        return HTCLIENT;
    }
    case WM_SIZING: {
        /* Force Aspect Ratio */
        if (monitor_idx >= 0) {
            RECT *prc = (RECT *)l_param;
            RECT m_rc = rbx_g_monitors[monitor_idx].rcMonitor;
            int mw = m_rc.right - m_rc.left;
            int mh = m_rc.bottom - m_rc.top;
            if (mh > 0 && mw > 0) {
                int w = prc->right - prc->left;
                int h = prc->bottom - prc->top;

                /* Depending on sizing edge, adjust width or height */
                switch (w_param) {
                case WMSZ_LEFT:
                case WMSZ_RIGHT:
                    prc->bottom = prc->top + (w * mh) / mw;
                    break;
                case WMSZ_TOP:
                case WMSZ_BOTTOM:
                    prc->right = prc->left + (h * mw) / mh;
                    break;
                case WMSZ_TOPLEFT:
                case WMSZ_TOPRIGHT:
                case WMSZ_BOTTOMLEFT:
                case WMSZ_BOTTOMRIGHT:
                    /* just adjust bottom to keep ratio with width */
                    prc->bottom = prc->top + (w * mh) / mw;
                    break;
                }
            }
            return TRUE;
        }
        break;
    }
    case WM_EXITSIZEMOVE: {
        if (monitor_idx >= 0) {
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
