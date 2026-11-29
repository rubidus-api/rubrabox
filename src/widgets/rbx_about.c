#include "rbx_about.h"
#include "../rbx_utils.h"
#include "../rbx_config.h"
#include "../rbx_globals.h"

static void close_about_window(HWND hwnd)
{
    if (rbx_g_about_wnd == hwnd) {
        rbx_g_about_wnd = NULL;
    }
    if (hwnd && IsWindow(hwnd)) {
        DestroyWindow(hwnd);
    }
}


void show_about_window(void)
{
    if (rbx_g_about_wnd && IsWindow(rbx_g_about_wnd)) {
        ShowWindow(rbx_g_about_wnd, SW_SHOWNORMAL);
        SetForegroundWindow(rbx_g_about_wnd);
        return;
    }

    /* WS_CLIPCHILDREN so the background fill stops at the text control instead
     * of painting under it and being painted over - the flicker the other
     * document windows already avoid this way. */
    rbx_g_about_wnd = CreateWindowExW(0, RBX_CLASS_ABOUT, L"about RubraBox", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                     CW_USEDEFAULT, CW_USEDEFAULT, SC(680), SC(560), NULL, NULL,
                                     GetModuleHandle(NULL), NULL);
    if (rbx_g_about_wnd) {
        ShowWindow(rbx_g_about_wnd, SW_SHOW);
    }
}

static LRESULT CALLBACK about_edit_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param,
                                                 UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    if (rbx_readonly_edit_common(hwnd, msg, w_param)) {
        return 0;
    }
    /* Ctrl+W closes this window, as it does in the other document windows.
     * Checked before Ctrl+C and the rest reach the read-only text. */
    if (msg == WM_KEYDOWN && w_param == 'W' && (GetKeyState(VK_CONTROL) < 0) && !(GetKeyState(VK_MENU) < 0)) {
        PostMessageW(GetParent(hwnd), WM_CLOSE, 0, 0);
        return 0;
    }
    if (msg == WM_KEYDOWN && w_param == VK_ESCAPE) {
        PostMessageW(GetParent(hwnd), WM_CLOSE, 0, 0);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, w_param, l_param);
}

LRESULT CALLBACK about_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    switch (msg) {
    case WM_DPICHANGED:
        /* Scale ownership stays with the floater/taskbox pair; just take the size. */
        rbx_apply_dpi_suggested_rect(hwnd, l_param);
        return 0;
    case WM_CREATE: {
        /* A page of text, so the document colours rather than the widgets'
         * inversion of the system theme. */
        rbx_apply_dwm_attributes_document(hwnd);
        double ws = rbx_window_scale(hwnd);
        /* Created empty and filled afterwards. The help (src/help.md) runs to
         * some ten thousand characters, and a window cannot be *created*
         * with a name that long: CreateWindowExW failed, no text box existed,
         * and F1 opened an empty frame when the whole README was the help.
         * WM_SETTEXT has no such limit. */
        HWND edit_wnd =
            CreateWindowExW(0, L"EDIT", NULL,
                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                            SCW(ws, 10), SCW(ws, 10), SCW(ws, 644), SCW(ws, 500), hwnd, (HMENU)100, GetModuleHandle(NULL), NULL);
        if (edit_wnd) {
            SendMessageW(edit_wnd, EM_SETLIMITTEXT, 0, 0); /* 0: as much as the control can hold */
            SendMessageW(edit_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
            SetWindowTextW(edit_wnd, RBX_ABOUT_TEXT_W);
            SetWindowSubclass(edit_wnd, about_edit_subclass_proc, 1, 0);
            disable_window_ime(edit_wnd);
        }
        return 0;
    }
    case WM_SIZE: {
        HWND edit_wnd = GetDlgItem(hwnd, 100);
        if (edit_wnd) {
            double ws = rbx_window_scale(hwnd);
            int w = (int)LOWORD(l_param) - SCW(ws, 20);
            int h = (int)HIWORD(l_param) - SCW(ws, 20);
            if (w < 0)
                w = 0;
            if (h < 0)
                h = 0;
            MoveWindow(edit_wnd, SCW(ws, 10), SCW(ws, 10), w, h, TRUE);
        }
        return 0;
    }
    case WM_ERASEBKGND:
        rbx_document_paint_background(hwnd, (HDC)w_param);
        return 1;
    case WM_SETTINGCHANGE:
        if (should_refresh_theme_on_setting_change(l_param)) {
            update_theme_colors();
            rbx_apply_dwm_attributes_document(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        return rbx_on_ctlcolor_document((HDC)w_param);
    case WM_KEYDOWN: {
        /* Reached when the focus is on the window rather than on the text,
         * which answers both keys through its subclass. */
        if (w_param == 'W' && (GetKeyState(VK_CONTROL) < 0) && !(GetKeyState(VK_MENU) < 0)) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
        if (w_param == VK_ESCAPE) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    case WM_CLOSE: {
        close_about_window(hwnd);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

