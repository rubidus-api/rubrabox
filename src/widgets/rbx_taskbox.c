#include "rbx_taskbox.h"
#include "../rbx_utils.h"
#include "../rbx_config.h"
#include "../rbx_globals.h"
#include "rbx_taskbox_internal.h"
#include "rbx_note.h"
#include "rbx_tabbox.h"
#include "rbx_avbox.h"
#include "rbx_hilite.h"
#include "rbx_clip.h"
#include "../rbx_tabs.h"
#include "../rbx_keys.h"
#include "rbx_floater.h"
#include "../rbx_caphook.h"

void update_size(int delta)
{
    int old_size = ABS(rbx_g_current_font_size);
    if (old_size < SC(16))
        old_size = SC(16);

    int new_size = old_size + (delta > 0 ? SC(2) : -SC(2));
    if (new_size < SC(16))
        new_size = SC(16);
    if (new_size > SC(128))
        new_size = SC(128);
    if (new_size == old_size)
        return;
    rbx_g_current_font_size = -new_size;
    save_taskbox_font_config();
    release_font_handle(&rbx_g_toolbar_btn_font, FALSE);

    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        RECT rc;
        GetWindowRect(rbx_g_taskbox_wnd, &rc);
        int border = rbx_box_band();
        int tb_width = (rc.right - rc.left) - border * 2;
        if (tb_width <= 0)
            tb_width = 1;

        int cols = get_items_per_row(tb_width, old_size);
        if (cols <= 0)
            cols = 1;

        /* Calculate exact width required for the SAME number of columns but NEW icon size */
        int exact_tb_width = rbx_snap_width_for_cols(cols, new_size);
        int new_w = exact_tb_width + border * 2;

        SetWindowPos(rbx_g_taskbox_wnd, NULL, 0, 0, new_w, rc.bottom - rc.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        load_shortcuts();
        update_layout(rbx_g_taskbox_wnd);
        rbx_taskbox_invalidate(TRUE);
    }
    refresh_window_list(TRUE);
}

/* Rebuild the interface font from what the globals now say, and hand it to
 * everything drawn in it.
 *
 * Split out of update_edit_font_size because the size is not the only thing
 * that can change: choosing a different family has to do all of the same work,
 * and a second copy of "and also tell the tooltip, and the About window, and
 * every monitor preview" is a list that would be missing an entry within a
 * release or two. */
void rbx_apply_ui_font(void)
{
    release_font_handle(&rbx_g_main_font, TRUE);
    /* The buttons' words and badges and the floater's four fonts are built
     * from the same family. They were left alone here, so choosing a different
     * interface font changed the status line and nothing else. Released, they
     * are rebuilt at the next paint. */
    release_font_handle(&rbx_g_toolbar_btn_font, FALSE);
    release_font_handle(&rbx_g_toolbar_badge_font, FALSE);
    rbx_floater_fonts_changed();

    rbx_g_main_font =
        CreateFontW(rbx_g_edit_font_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                    CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, rbx_g_font_name);
    if (!rbx_g_main_font)
        rbx_g_main_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    if (rbx_g_edit_msg_wnd) {
        SendMessageW(rbx_g_edit_msg_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        InvalidateRect(rbx_g_edit_msg_wnd, NULL, TRUE);
    }

    if (rbx_g_tooltip_wnd) {
        SendMessageW(rbx_g_tooltip_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
    }

    /* The about edit also uses rbx_g_main_font; without this it keeps the destroyed handle. */
    if (rbx_g_about_wnd && IsWindow(rbx_g_about_wnd)) {
        HWND about_edit = GetDlgItem(rbx_g_about_wnd, 100);
        if (about_edit) {
            SendMessageW(about_edit, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        }
    }

    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        update_layout(rbx_g_taskbox_wnd);
        rbx_taskbox_invalidate(TRUE);
    }

    for (int i = 0; i < rbx_g_monitor_count; ++i) {
        if (rbx_g_monitors[i].hwnd && IsWindow(rbx_g_monitors[i].hwnd)) {
            HWND edit_wnd = GetDlgItem(rbx_g_monitors[i].hwnd, 104);
            if (edit_wnd) {
                SendMessageW(edit_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
                /* Trigger WM_SIZE to recalculate edit box height */
                RECT rc;
                GetClientRect(rbx_g_monitors[i].hwnd, &rc);
                SendMessageW(rbx_g_monitors[i].hwnd, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
                InvalidateRect(rbx_g_monitors[i].hwnd, NULL, TRUE);
            }
        }
    }
}

int rbx_taskbox_icon_point_size(void)
{
    double ws = (rbx_g_scale_factor > 0) ? rbx_g_scale_factor : 1.0;
    int px = ABS(rbx_g_current_font_size);
    if (px <= 0)
        px = SC(24);
    return (int)(px / ws + 0.5);
}

void rbx_set_taskbox_icon_point_size(int points)
{
    int px = SC(points);
    if (px < SC(16))
        px = SC(16);
    if (px > SC(128))
        px = SC(128);
    if (px == ABS(rbx_g_current_font_size))
        return;

    rbx_g_current_font_size = -px;
    save_taskbox_font_config();

    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        update_layout(rbx_g_taskbox_wnd);
        rbx_taskbox_invalidate(TRUE);
    }
    if (rbx_g_toolbar_wnd && IsWindow(rbx_g_toolbar_wnd)) {
        update_toolbar_tooltips(rbx_g_toolbar_wnd);
        InvalidateRect(rbx_g_toolbar_wnd, NULL, TRUE);
    }
}

void update_edit_font_size(int delta)
{
    int old_size = ABS(rbx_g_edit_font_size);
    if (old_size < SC(12))
        old_size = SC(12);

    int new_size = old_size + (delta > 0 ? SC(2) : -SC(2));
    if (new_size < SC(12))
        new_size = SC(12);
    if (new_size > SC(128))
        new_size = SC(128);
    if (new_size == old_size)
        return;

    rbx_g_edit_font_size = -new_size;
    save_taskbox_font_config();
    rbx_apply_ui_font();
}

/* The interface text size in points, and setting it outright - what the font
 * chooser hands back, as against the two-point steps Ctrl+Plus walks. */
int rbx_ui_font_point_size(void)
{
    double ws = (rbx_g_scale_factor > 0) ? rbx_g_scale_factor : 1.0;
    int px = ABS(rbx_g_edit_font_size);
    if (px <= 0)
        px = SC(16);
    return (int)(px / ws + 0.5);
}

void rbx_set_ui_font_point_size(int points)
{
    if (points < 6)
        points = 6;
    if (points > 96)
        points = 96;

    int px = SC(points);
    if (px < SC(12))
        px = SC(12);
    if (px > SC(128))
        px = SC(128);

    rbx_g_edit_font_size = -px;
    save_taskbox_font_config();
    rbx_apply_ui_font();
}

void update_taskbox_alpha(int delta)
{
    if (!rbx_step_alpha_value(&rbx_g_taskbox_alpha, delta))
        return;
    if (rbx_g_taskbox_wnd) {
        SetLayeredWindowAttributes(rbx_g_taskbox_wnd, RBX_TRANSPARENT_KEY, rbx_g_taskbox_alpha, LWA_COLORKEY | LWA_ALPHA);
    }
    if (rbx_g_toolbar_wnd) {
        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    }
    save_alpha_config();
}

void set_taskbox_opacity_pct(int pct)
{
    if (pct < 30)
        pct = 30;
    if (pct > 100)
        pct = 100;
    int alpha = (pct * 255 + 50) / 100;
    if (alpha < RBX_MIN_ALPHA)
        alpha = RBX_MIN_ALPHA;
    if (alpha > RBX_MAX_ALPHA)
        alpha = RBX_MAX_ALPHA;
    rbx_g_taskbox_alpha = (BYTE)alpha;
    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        SetLayeredWindowAttributes(rbx_g_taskbox_wnd, RBX_TRANSPARENT_KEY, rbx_g_taskbox_alpha, LWA_COLORKEY | LWA_ALPHA);
    }
    if (rbx_g_toolbar_wnd) {
        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    }
    save_alpha_config();
}

int taskbox_toolbar_icon_size(void)
{
    int icon_size = ABS(rbx_g_current_font_size);
    if (icon_size < SC(16))
        icon_size = SC(16);
    return icon_size;
}

typedef struct RbxTaskboxLayoutState {
    RECT sizemove_start_rect;
} RbxTaskboxLayoutState;

RbxTaskboxFocusState rbx_taskbox_focus = {0, 0};

/* Consecutive 100 ms hover-check ticks with the cursor outside the taskbox. */
static int s_hover_outside_ticks = 0;

void hide_taskbox(HWND hwnd)
{
    if (hwnd == NULL)
        return;
    /* The list belongs to a button on this window, so it goes when the window
     * does - and closing it is what sends anything it was holding back. */
    rbx_tabbox_close();
    rbx_avbox_close();
    /* A filter does not outlive the box it filters (R1.23). */
    rbx_taskbox_filter_end();
    /* The hover-check timer must die on every hide path, not only its own collapse. */
    KillTimer(hwnd, RBX_TIMER_HOVER_CHECK);
    s_hover_outside_ticks = 0;
    /* Same reasoning, one layer up: with the taskbox gone there is no icon
     * being pointed at, so the outline has nothing left to answer for. */
    rbx_hilite_hide();
    if (rbx_g_floater_wnd) {
        RECT f_rc;
        GetWindowRect(rbx_g_floater_wnd, &f_rc);
        int fw = f_rc.right - f_rc.left;
        int fh = f_rc.bottom - f_rc.top;

        /* Return to where the floater sat before it expanded, rather than to the
         * center of a taskbox that may have been pushed away from a screen edge -
         * but follow the taskbox if it was moved (dragged, nudged with Alt+arrows,
         * resized, or sent aside by the M button) while it was open. */
        RECT t_rc;
        GetWindowRect(hwnd, &t_rc);
        int fx, fy;
        if (rbx_g_floater_home_valid) {
            MONITORINFO mi;
            SecureZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
            /* The whole monitor, not its work area: the floater may sit on the
             * taskbar (R1.5), and the work area would pull it off at every
             * collapse. The taskbox itself stays in the work area. */
            if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
                work = mi.rcMonitor;

            RbxBox home = {rbx_g_floater_home_rect.left, rbx_g_floater_home_rect.top,
                          rbx_g_floater_home_rect.left + fw, rbx_g_floater_home_rect.top + fh};
            RbxBox from = {rbx_g_taskbox_expand_rect.left, rbx_g_taskbox_expand_rect.top,
                          rbx_g_taskbox_expand_rect.right, rbx_g_taskbox_expand_rect.bottom};
            RbxBox to = {t_rc.left, t_rc.top, t_rc.right, t_rc.bottom};
            RbxBox work_box = {work.left, work.top, work.right, work.bottom};
            RbxBox moved = rbx_calc_follow_move(home, from, to, work_box);
            fx = moved.left;
            fy = moved.top;
        } else {
            fx = t_rc.left + (t_rc.right - t_rc.left) / 2 - fw / 2;
            fy = t_rc.top + (t_rc.bottom - t_rc.top) / 2 - fh / 2;
        }

        /* Take foreground only while this process still owns it; the auto-collapse
         * path must not steal focus from the application the user switched to.
         *
         * Nor from one of this program's own document windows - the settings
         * window, a note, the clipboard, the command box, About - or from a
         * dialog one of them has up. They belong to this process too, and that
         * was enough to lose them the keyboard: open the settings window from
         * the Set list, let the taskbox fold away behind it, and the window
         * that had just been opened stopped answering keys. Asked before the
         * floater is shown, because showing it is itself an activation unless
         * it is shown without one. */
        HWND fg_wnd = GetForegroundWindow();
        DWORD fg_pid = 0;
        if (fg_wnd)
            GetWindowThreadProcessId(fg_wnd, &fg_pid);
        BOOL fg_is_document = fg_wnd && rbx_is_document_window(GetAncestor(fg_wnd, GA_ROOTOWNER));
        BOOL take_foreground = !fg_wnd || (fg_pid == GetCurrentProcessId() && !fg_is_document);

        SetWindowPos(rbx_g_floater_wnd, HWND_TOPMOST, fx, fy, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        ShowWindow(rbx_g_floater_wnd, take_foreground ? SW_SHOW : SW_SHOWNA);
        /* Hidden, moved, shown again - the sequence that leaves a layered
         * window composited from a surface it no longer matches. Both halves
         * are set again here, where it happens most. */
        rbx_floater_refresh_surface();
        if (take_foreground)
            SetForegroundWindow(rbx_g_floater_wnd);
        rbx_floater_keep_above_taskbar(rbx_g_floater_wnd);
        save_floater_geometry_config(fx, fy, fw, fh);
        rbx_g_floater_home_valid = FALSE;
    }
    ShowWindow(hwnd, SW_HIDE);
    load_shortcuts_if_changed();
    /* With the grouped layout the shortcuts are rows of the grid, so a folder
     * that gained or lost one changes how tall the window has to be. */
    update_layout(hwnd);
    update_toolbar_tooltips(rbx_g_toolbar_wnd);
    InvalidateRect(rbx_g_toolbar_wnd, NULL, TRUE);
}

/* Where a function button is, on screen. The box anchors to it, and the box is
 * opened from here as well as from the hover, so the answer is worked out in
 * one place. */
static BOOL taskbox_toolbar_button_screen_rect(int index, RECT *out)
{
    if (!out || !rbx_g_toolbar_wnd || !IsWindow(rbx_g_toolbar_wnd))
        return FALSE;
    if (index < 0 || index >= rbx_toolbar_grid_buttons())
        return FALSE;

    RECT rc;
    GetClientRect(rbx_g_toolbar_wnd, &rc);
    get_toolbar_item_rect(1, index, rc.right, rc.bottom, taskbox_toolbar_icon_size(), out);
    if (IsRectEmpty(out))
        return FALSE;
    InflateRect(out, SC(4), SC(4));
    MapWindowPoints(rbx_g_toolbar_wnd, NULL, (POINT *)out, 2);
    return TRUE;
}

/* Where the pointer was when the keyboard took over. Movement away from here is
 * what hands control back; a couple of pixels is not movement, it is a desk. */
static POINT s_keyboard_mode_pos = {0, 0};

void rbx_keyboard_mode_begin(void)
{
    rbx_g_keyboard_mode = TRUE;
    GetCursorPos(&s_keyboard_mode_pos);
}

void rbx_keyboard_mode_check_pointer(void)
{
    if (!rbx_g_keyboard_mode)
        return;

    POINT pt;
    if (!GetCursorPos(&pt))
        return;

    long dx = (long)pt.x - (long)s_keyboard_mode_pos.x;
    long dy = (long)pt.y - (long)s_keyboard_mode_pos.y;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    if (dx > 3 || dy > 3)
        rbx_g_keyboard_mode = FALSE;
}

/* Which list a button carries, and how to open it. Three buttons have one -
 * Dir, Set and Opt - and every path that opens one (a click, a hover, the
 * keyboard arriving) asks these rather than repeating the mapping, because
 * three copies of it is how one of them ends up disagreeing. */

/* ...and all three open on arrival.
 *
 * Dir reads a list already in memory and Set reads values already cached. The
 * A/V list costs more - assembling it enumerates the audio endpoints through
 * COM and asks every display for its scaling - and until 2026-10-17 it opened
 * only when chosen for that reason. The owner asked for it to open on a hover
 * like the other two, and a button that answers the pointer differently from
 * its neighbours is the bigger surprise. */
BOOL taskbox_button_box_opens_on_arrival(int index)
{
    return taskbox_box_mode_for_button(index) >= 0;
}

int taskbox_box_mode_for_button(int index)
{
    switch (rbx_toolbar_builtin_click_role(index)) {
    case RBX_TOOLBAR_CLICK_OPEN_DIRS:
        return RBX_BOX_DIRS;
    case RBX_TOOLBAR_CLICK_OPEN_CONTROLS:
        return RBX_BOX_CONTROLS;
    default:
        return -1;
    }
}

void taskbox_open_box_for_button(int index, const RECT *anchor)
{
    if (!anchor)
        return;
    switch (taskbox_box_mode_for_button(index)) {
    case RBX_BOX_DIRS:
        rbx_tabbox_open_dirs(anchor);
        break;
    case RBX_BOX_CONTROLS:
        rbx_tabbox_open_controls(anchor);
        break;
    case RBX_BOX_MENU:
        rbx_tabbox_open_menu(anchor);
        break;
    default:
        break;
    }
}

void activate_toolbar_item(int index)
{
    if (index < 0)
        return;
    /* A button or a shortcut chosen is the end of a search (R1.23): a list or
     * a window opening over a live filter would lose its keys to it. */
    rbx_taskbox_filter_end();

    /* The buttons that carry a list are answered here rather than as three more
     * cases below, because that is what this went wrong as: an empty case label
     * for the menu, left behind when the menu became a list, quietly joined the
     * case under it and Opt started opening the command box. A bare label
     * falling into its neighbour is legal C and draws no warning. Asking the
     * one function that knows which buttons carry a list leaves nothing to
     * drift.
     *
     * A click is the same ask as the hover, so it toggles: pointing at the
     * button already opened the list, and clicking it again is how anyone puts
     * a list away. */
    int box_mode = taskbox_box_mode_for_button(index);
    if (box_mode >= 0) {
        if (rbx_tabbox_is_open() && rbx_tabbox_mode() == box_mode) {
            rbx_tabbox_close();
            return;
        }
        RECT anchor;
        if (!taskbox_toolbar_button_screen_rect(index, &anchor))
            return;
        taskbox_open_box_for_button(index, &anchor);
        /* Activating a button is something the keyboard does as much as the
         * mouse, and a list that opens without taking the arrows leaves the
         * keyboard pointing at the button it just used. */
        rbx_tabbox_enter();
        return;
    }

    switch (rbx_toolbar_builtin_click_role(index)) {
    case RBX_TOOLBAR_CLICK_NONE:
        break;
    case RBX_TOOLBAR_CLICK_OPEN_MENU:
        rbx_tabbox_close();
        rbx_avbox_toggle(RBX_AVBOX_SECTION_AUDIO, -1);
        break;
    case RBX_TOOLBAR_CLICK_EXIT_APP:
        if (rbx_g_floater_wnd)
            PostMessageW(rbx_g_floater_wnd, WM_COMMAND, RBX_IDM_CLOSE_APP, 0);
        break;
    case RBX_TOOLBAR_CLICK_RECORDER_BACKUP:
        /* Posted, so the folder box runs from the floater's own loop and not
         * inside this click, with the toolbar's capture and hover state still
         * mid-flight. */
        if (rbx_g_floater_wnd)
            PostMessageW(rbx_g_floater_wnd, WM_COMMAND, RBX_IDM_RECBAK, 0);
        break;
    case RBX_TOOLBAR_CLICK_TOGGLE_DESKTOP: {
        static BOOL is_desktop_shown = FALSE;
        is_desktop_shown = !is_desktop_shown;
        EnumWindows(minimize_restore_enum_proc, (LPARAM)is_desktop_shown);
        break;
    }
    case RBX_TOOLBAR_CLICK_SHOW_COMMANDBOX:
        show_commandbox_window();
        break;
    case RBX_TOOLBAR_CLICK_SHOW_NOTES:
        show_note_list_window();
        break;
    case RBX_TOOLBAR_CLICK_SHOW_CLIPBOARD:
        rbx_clip_toggle_window();
        break;
    case RBX_TOOLBAR_CLICK_TOGGLE_MUTE:
        set_system_mute(!get_system_mute());
        /* Said outright on the status line as well: the plate drops to the
         * bottom of its ramp, but only the words say it is mute rather than a
         * volume of nothing. */
        rbx_toolbar_value_announce(RBX_TOOL_ICON_VOLUME);
        break;
    case RBX_TOOLBAR_CLICK_OPEN_SCALE_MENU:
        /* Anchored at the button rather than at the pointer (l_param 0), so the
         * keyboard reaches this the same way the mouse does. */
        if (rbx_g_toolbar_wnd)
            toolbar_controller_show_scale_menu(rbx_g_toolbar_wnd, index, taskbox_toolbar_icon_size(), 0);
        break;
    case RBX_TOOLBAR_CLICK_RELOCATE_AWAY:
        /* A click on M (no drag) sends the pair to the first free cardinal slot. */
        rbx_relocate_taskbox_away(rbx_g_taskbox_wnd);
        break;
    case RBX_TOOLBAR_CLICK_TOGGLE_PIN:
        /* Pinned, the taskbox ignores the hover-out collapse; every explicit
         * close (X, Esc, the hotkey, a floater click) still works. */
        rbx_g_taskbox_pinned = !rbx_g_taskbox_pinned;
        append_message(rbx_g_taskbox_pinned ? L"Taskbox pinned open." : L"Taskbox unpinned.");
        update_toolbar_tooltips(rbx_g_toolbar_wnd);
        if (rbx_g_toolbar_wnd)
            InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
        break;
    default:
        break;
    }

    if (index >= RBX_SHORTCUT_BUTTON_ID(0)) {
        int s_idx = index - RBX_SHORTCUT_BUTTON_ID(0);
        if (s_idx >= 0 && s_idx < rbx_g_shortcut_count) {
            /* One path for every way a shortcut is launched - a click in the
             * the grid, Space on it, Shift and its letter, Run in its menu - so
             * they cannot come to behave differently. Any box that is up
             * closes: the program is where the reader is going. The taskbox
             * stays. */
            rbx_tabbox_close();
            ShellExecuteW(NULL, L"open", rbx_g_shortcuts[s_idx].path, NULL, NULL, SW_SHOWNORMAL);
        }
    }
}

void activate_taskbar_item(int index)
{
    if (index < 0 || index >= rbx_g_window_count)
        return;
    rbx_taskbox_filter_end();
    HWND target = rbx_g_window_items[index].hwnd;

    /* Going to a window means leaving the dashboard: collapse first, then
     * raise. Collapsing first is what makes the target the last window to
     * take the foreground, and doing it here rather than in the callers is
     * what makes the keyboard behave like the mouse - a click happened to
     * collapse the taskbox as a side effect of the pointer being elsewhere,
     * and Space had no such accident to rely on. */
    rbx_tabbox_close();
    if (rbx_g_taskbox_wnd && IsWindowVisible(rbx_g_taskbox_wnd))
        hide_taskbox(rbx_g_taskbox_wnd);

    if (rbx_g_window_items[index].is_tab) {
        /* Raises the window and selects the tab; if the tab has gone the window
         * still comes forward, which is the useful half of the answer. */
        rbx_tabs_activate(target, rbx_g_window_items[index].tab_index);
        return;
    }

    if (IsWindow(target)) {
        if (IsIconic(target))
            ShowWindow(target, SW_RESTORE);
        rbx_force_foreground(target);
    }
}

static void taskbox_filter_show_line(void);

void update_focus_message(int override_type, int override_index)
{
    if (override_type == -1 && override_index == -1) {
        return;
    }
    /* While a filter is typed, the line is the query: a hover or a step
     * saying a title would wipe what the reader is typing. */
    if (rbx_g_taskbox_filter_on) {
        taskbox_filter_show_line();
        return;
    }

    int type = (override_type == -2) ? rbx_taskbox_focus.area : override_type;
    int index = (override_index == -2) ? rbx_taskbox_focus.index : override_index;

    if (type == 0) {
        if (index >= 0 && index < rbx_g_window_count) {
            append_message(rbx_g_window_items[index].title);
        }
    } else if (type == 1) {
        if (index >= 0 && index < rbx_toolbar_grid_buttons()) {
            const WCHAR *focus_text = rbx_toolbar_builtin_focus_text(index);
            /* Vol, Mon and Alp lead with their reading, so arriving on one says
             * where it stands before saying what it does; the reading is first
             * because the line is narrow and its end is what gets cut. */
            WCHAR value_str[64];
            if (rbx_toolbar_builtin_has_value(index) &&
                rbx_toolbar_builtin_value_text(index, RBX_TOOLBAR_TEXT_FOCUS, value_str, RBX_ARRAYSIZE(value_str))) {
                WCHAR line[256];
                if (focus_text && SUCCEEDED(rbx_wsprintf(line, RBX_ARRAYSIZE(line), L"%ls  |  %ls", value_str,
                                                               focus_text)))
                    append_message(line);
                else
                    append_message(value_str);
            } else if (focus_text) {
                append_message(focus_text);
            }
        } else if (index >= RBX_SHORTCUT_BUTTON_ID(0) && index < RBX_SHORTCUT_BUTTON_ID(rbx_g_shortcut_count)) {
            /* A shortcut on the grid: its name, as a window's title is said. */
            append_message(rbx_g_shortcuts[index - RBX_SHORTCUT_BUTTON_ID(0)].name);
        }
    }
}

void reset_taskbox_focus(void)
{
    rbx_taskbox_focus.area = 0;
    rbx_taskbox_focus.index = 0;
    update_focus_message(-2, -2);
}

void rbx_taskbox_grid_changed(void)
{
    /* Switching the grouped layout off takes the shortcuts off the grid: a
     * focus left on one of them would be on nothing. */
    if (rbx_taskbox_focus.area == 1 && rbx_taskbox_focus.index >= RBX_SHORTCUT_BUTTON_ID(rbx_toolbar_grid_shortcuts()))
        reset_taskbox_focus();
    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        update_layout(rbx_g_taskbox_wnd);
        if (rbx_g_toolbar_wnd)
            InvalidateRect(rbx_g_toolbar_wnd, NULL, TRUE);
    }
}

void rbx_taskbox_buttons_changed(void)
{
    /* BakREC came or went: it is the last button, and every shortcut's id is
     * one more or one less than it was. A focus on either would now name a
     * different item, or none. */
    if (rbx_taskbox_focus.area == 1 && rbx_taskbox_focus.index >= RBX_TOOL_ICON_RECBAK)
        reset_taskbox_focus();
    rbx_taskbox_grid_changed();
}

/* Shared by interactive resize and WM_EXITSIZEMOVE: pick the column count that
 * best fits the requested window height. */
int taskbox_cols_from_height(int window_height, int icon_size, int border, int total_items)
{
    int row_height = icon_size + SC(10);
    int available_toolbar_h = window_height - (border * 2 + rbx_toolbar_header_height(icon_size));
    int target_rows = (available_toolbar_h - SC(10) + row_height / 2) / row_height;
    if (target_rows < 1)
        target_rows = 1;
    if (target_rows > total_items)
        target_rows = total_items;
    /* The fewest columns that fit that many rows - which, with the grouped
     * layout, is not a division: each group wraps on its own. */
    return rbx_toolbar_cols_for_rows(target_rows);
}

/* The status line's edge (owner, 2026-11-12, 2026-11-13): the control keeps
 * WS_EX_CLIENTEDGE, so its size and the room round the text stay what they
 * were, but the sunken bevel in that edge is painted over with the box's own
 * background - no line - so the line reads as text on the box, flash colour
 * included while the taskbox flashes. */
static void edit_paint_flat_edge(HWND hwnd)
{
    RECT wr, cr;
    if (!GetWindowRect(hwnd, &wr) || !GetClientRect(hwnd, &cr))
        return;
    MapWindowPoints(hwnd, NULL, (POINT *)&cr, 2);
    OffsetRect(&cr, -wr.left, -wr.top);
    OffsetRect(&wr, -wr.left, -wr.top);
    HDC dc = GetWindowDC(hwnd);
    if (!dc)
        return;
    ExcludeClipRect(dc, cr.left, cr.top, cr.right, cr.bottom);
    BOOL flashing = rbx_g_taskbox_highlight_ticks > 0 && (rbx_g_taskbox_highlight_ticks % 2 != 0);
    HBRUSH inside = rbx_cached_solid_brush(flashing ? RBX_COLOR_BG_FLASH : RBX_COLOR_BG_DEFAULT);
    if (inside)
        FillRect(dc, &wr, inside);
    ReleaseDC(hwnd, dc);
}

LRESULT CALLBACK edit_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param, UINT_PTR mid_subclass,
                                    DWORD_PTR dw_ref_data)
{
    if (rbx_readonly_edit_common(hwnd, msg, w_param)) {
        return 0;
    }
    switch (msg) {
    case WM_NCPAINT:
        edit_paint_flat_edge(hwnd);
        return 0;
    case WM_LBUTTONDOWN: {
        ReleaseCapture();
        SendMessageW(GetParent(hwnd), WM_SYSCOMMAND, SC_MOVE | 0x0002, 0);
        return 0;
    }
    case WM_KEYDOWN: {
        if (w_param == VK_F2) {
            if (rbx_g_floater_wnd)
                PostMessageW(rbx_g_floater_wnd, WM_RBUTTONUP, 0, 0);
            return 0;
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        if (LOWORD(w_param) & MK_CONTROL) {
            short delta = (short)HIWORD(w_param);
            update_edit_font_size(delta > 0 ? 1 : -1);
            return 0;
        } else if (GetKeyState(VK_MENU) < 0) {
            short delta = (short)HIWORD(w_param);
            update_taskbox_alpha(delta > 0 ? 1 : -1);
            return 0;
        }
        break;
    }
    case WM_CONTEXTMENU: {
        (void)l_param;
        rbx_tabbox_close();
        rbx_avbox_open(RBX_AVBOX_SECTION_AUDIO, -1);
        return 0;
    }
    }
    return DefSubclassProc(hwnd, msg, w_param, l_param);
}

void update_layout(HWND hwnd)
{
    if (!hwnd || !rbx_g_edit_msg_wnd || !rbx_g_toolbar_wnd || !rbx_g_main_font)
        return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int width = rc.right;
    int border = rbx_box_band();

    int edit_height = rbx_measure_edit_height(rbx_g_edit_msg_wnd, rbx_g_main_font, rbx_g_scale_factor);

    int tb_width = width - (border * 2);
    if (tb_width <= 0)
        tb_width = 1;

    /* Calculate necessary height for the taskbox based on columns and rows */
    int icon_size = taskbox_toolbar_icon_size();
    int cols = get_items_per_row(tb_width, icon_size);
    if (cols <= 0)
        cols = 1;
    int rows = rbx_toolbar_rows_for_cols(cols);

    RECT win_rc;
    GetWindowRect(hwnd, &win_rc);
    int current_height = win_rc.bottom - win_rc.top;
    int current_width = win_rc.right - win_rc.left;

    /* The toolbar takes the whole inside of the frame: the header strip at
     * its top, the grid under it. */
    int req_toolbar_height = rbx_toolbar_height_for_rows(rows, icon_size);
    int required_total_height = border * 2 + req_toolbar_height;

    int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
    int required_total_width = border * 2 + exact_tb_width;

    /* If the current window size is different from required, resize it */
    if (!rbx_g_in_sizemove) {
        if (current_height != required_total_height || current_width != required_total_width) {
            SetWindowPos(hwnd, NULL, 0, 0, required_total_width, required_total_height,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            return; /* SetWindowPos will trigger WM_SIZE, calling update_layout again */
        }
    }

    /* The status line is the header strip, the toolbar's whole width, over the
     * toolbar (which clips it out - WS_CLIPSIBLINGS) against the frame's top
     * and left edges. */
    MoveWindow(rbx_g_toolbar_wnd, border, border, exact_tb_width, req_toolbar_height, TRUE);
    SetWindowPos(rbx_g_edit_msg_wnd, HWND_TOP, border, border, exact_tb_width, edit_height, SWP_NOACTIVATE);
    update_toolbar_tooltips(rbx_g_toolbar_wnd);
}

static LRESULT taskbox_controller_on_create(HWND hwnd)
{
    /* 툴바 클래스는 다른 클래스들과 함께 공유 등록 테이블에서 등록됨 */

    /* UI용 일반 폰트 생성 (아이콘 크기와 분리) */
    rbx_g_main_font =
        CreateFontW(rbx_g_edit_font_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                    CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, rbx_g_font_name);
    if (!rbx_g_main_font)
        rbx_g_main_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    rbx_g_toolbar_wnd = CreateWindowExW(0, RBX_CLASS_TOOLBAR, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0, hwnd,
                                       (HMENU)RBX_IDC_TOOLBAR, GetModuleHandle(NULL), NULL);

    rbx_g_edit_msg_wnd =
        CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", NULL,
                        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_READONLY, 0, 0, 0, 0, hwnd,
                        (HMENU)RBX_IDC_EDIT_MSG, GetModuleHandle(NULL), NULL);
    if (rbx_g_edit_msg_wnd) {
        SendMessageW(rbx_g_edit_msg_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        SetWindowTextW(rbx_g_edit_msg_wnd, L"Ready  |  Ctrl+O: A/V  |  ?: F1");
        rbx_g_status_is_welcome = TRUE;
        rbx_g_edit_msg_tick = GetTickCount64();
        SetWindowSubclass(rbx_g_edit_msg_wnd, edit_subclass_proc, 0, 0);
        disable_window_ime(rbx_g_edit_msg_wnd);
    }

    /* 툴팁 생성: 메인 윈도우를 소유자로 지정하되 TOPMOST 유지 */
    rbx_g_tooltip_wnd =
        CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT,
                        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd, NULL, GetModuleHandle(NULL), NULL);

    if (rbx_g_tooltip_wnd) {
        SendMessageW(rbx_g_tooltip_wnd, TTM_SETMAXTIPWIDTH, 0, SC(1000));
        /* 툴팁 폰트도 DPI 배율이 적용된 폰트로 설정 */
        SendMessageW(rbx_g_tooltip_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        /* Delay slightly longer so hovering icons opens lists before tooltips collide. */
        SendMessageW(rbx_g_tooltip_wnd, TTM_SETDELAYTIME, TTDT_INITIAL, 450);
        /* 시스템 테마를 해제하여 설정한 폰트와 컬러가 적용되게 함 */
        SendMessageW(rbx_g_tooltip_wnd, CCM_SETWINDOWTHEME, 0, (LPARAM)L"");
        SendMessageW(rbx_g_tooltip_wnd, TTM_SETTIPBKCOLOR, rbx_g_color_scheme_selected.bg, 0);
        SendMessageW(rbx_g_tooltip_wnd, TTM_SETTIPTEXTCOLOR, rbx_g_color_scheme_selected.text, 0);
    }

    /* taskbar_wnd creation removed */

    load_shortcuts();
    refresh_window_list(TRUE);
    update_toolbar_tooltips(rbx_g_toolbar_wnd);

    /* 창 테두리 및 모서리 등 DWM 속성 설정 */
    apply_dwm_attributes(hwnd);

    SetLayeredWindowAttributes(hwnd, RBX_TRANSPARENT_KEY, rbx_g_taskbox_alpha, LWA_COLORKEY | LWA_ALPHA);
    SetTimer(hwnd, RBX_TIMER_TASKBOX_REFRESH, 1000, NULL); /* 1초마다 시계 및 목록 갱신 */
    return 0;
}

static LRESULT taskbox_controller_on_paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    /* A filled box (owner, 2026-11-13, norma_ui N-D6): the scheme's
     * background everywhere, corner brackets on top. It was the colour key
     * from 2026-08-13 until then, the desktop showing through the gaps; the
     * window keeps LWA_COLORKEY, which now matches nothing here, so the
     * option's opacity (LWA_ALPHA) is the only see-through left - and the gaps
     * take the mouse again.
     *
     * The attention flash fills it as before. */
    COLORREF bg_color = RBX_COLOR_BG_DEFAULT;
    if (rbx_g_taskbox_highlight_ticks > 0 && (rbx_g_taskbox_highlight_ticks % 2 != 0)) {
        bg_color = RBX_COLOR_BG_FLASH;
    }
    HBRUSH hbr_bg = rbx_cached_solid_brush(bg_color);
    if (hbr_bg) {
        FillRect(hdc, &rc, hbr_bg);
    }

    /* 외곽선 그리기 */
    int border = rbx_box_band();
    HWND fg = GetForegroundWindow();
    BOOL is_focused = (fg == hwnd || IsChild(hwnd, fg));
    /* norma_ui's box (N-D6): the corner brackets are the whole edge - accent2
     * while the taskbox has the keyboard. */
    rbx_paint_box_frame(hdc, &rc, border, is_focused);
    EndPaint(hwnd, &ps);
    return 0;
}
/* ------------------------------------------------------------ the filter
 *
 * R1.23 (owner, 2026-12-06): `/` or Ctrl+F, then type. The query is matched as
 * the Notes search is (rbx_calc_filter_match): windows by title and exe name,
 * shortcuts by name. Nothing moves - the cells that do not match are dimmed
 * where they are, so the badges and the box keep their places. While it is on,
 * every key is the filter's first: letters type (the bare-letter grid keys
 * would otherwise take them), Space separates words, the arrows and Tab step
 * between the matches, Enter runs the focused one, Backspace takes a letter
 * back, and Esc ends it - the next Esc folds the taskbox as always. */

BOOL rbx_taskbox_filter_item_matches(int type, int index)
{
    if (!rbx_g_taskbox_filter_on)
        return TRUE;
    if (type == 0) {
        if (index < 0 || index >= rbx_g_window_count)
            return FALSE;
        const wchar_t *fields[2] = {rbx_g_window_items[index].title, rbx_g_window_items[index].process_name};
        return rbx_calc_filter_match(rbx_g_taskbox_filter, fields, 2) ? TRUE : FALSE;
    }
    if (type == 1 && index >= RBX_SHORTCUT_BUTTON_ID(0) && index < RBX_SHORTCUT_BUTTON_ID(rbx_g_shortcut_count)) {
        const wchar_t *fields[1] = {rbx_g_shortcuts[index - RBX_SHORTCUT_BUTTON_ID(0)].name};
        return rbx_calc_filter_match(rbx_g_taskbox_filter, fields, 1) ? TRUE : FALSE;
    }
    return FALSE;
}

/* The matching cells in cell order, which is reading order on the grid. */
static int taskbox_filter_cells(const RbxGrid *grid, int *cells, int cap)
{
    int count = 0;
    for (int cell = 0; cell < grid->cells && count < cap; ++cell) {
        int type = -1, index = -1;
        if (rbx_calc_grid_item(grid, cell, &type, &index) && rbx_taskbox_filter_item_matches(type, index))
            cells[count++] = cell;
    }
    return count;
}

static void taskbox_filter_grid(RbxGrid *grid)
{
    RECT rc_toolbar = {0};
    if (rbx_g_toolbar_wnd)
        GetClientRect(rbx_g_toolbar_wnd, &rc_toolbar);
    rbx_toolbar_grid(rc_toolbar.right, rc_toolbar.bottom, taskbox_toolbar_icon_size(), grid);
}

static void taskbox_filter_show_line(void)
{
    if (!rbx_g_edit_msg_wnd)
        return;
    int matches = 0;
    for (int i = 0; i < rbx_g_window_count; ++i)
        matches += rbx_taskbox_filter_item_matches(0, i) ? 1 : 0;
    for (int i = 0; i < rbx_toolbar_grid_shortcuts(); ++i)
        matches += rbx_taskbox_filter_item_matches(1, RBX_SHORTCUT_BUTTON_ID(i)) ? 1 : 0;
    WCHAR line[RBX_TASKBOX_FILTER_CCH + 96];
    if (FAILED(rbx_wsprintf(line, RBX_ARRAYSIZE(line), L"/%ls  |  %d %ls  |  Enter: open  Esc: clear",
                            rbx_g_taskbox_filter, matches, matches == 1 ? L"match" : L"matches")))
        return;
    append_message(line);
}

/* The focus moves `step` matches on, or (step 0) to the first match - a
 * changed query always starts from the top - and the outline follows a
 * window as the arrows' does. */
static void taskbox_filter_move(int step)
{
    RbxGrid grid;
    taskbox_filter_grid(&grid);
    int cells[RBX_MAX_WINDOW_ITEMS + RBX_MAX_SHORTCUTS];
    int count = taskbox_filter_cells(&grid, cells, (int)RBX_ARRAYSIZE(cells));
    if (count > 0) {
        int current = (step == 0) ? -1 : rbx_calc_grid_cell(&grid, rbx_taskbox_focus.area, rbx_taskbox_focus.index);
        int cell = rbx_calc_filter_step(cells, count, current, step);
        int type = -1, index = -1;
        if (rbx_calc_grid_item(&grid, cell, &type, &index)) {
            rbx_taskbox_focus.area = type;
            rbx_taskbox_focus.index = index;
        }
        if (rbx_taskbox_focus.area == 0 && rbx_taskbox_focus.index >= 0 &&
            rbx_taskbox_focus.index < rbx_g_window_count)
            rbx_hilite_show(rbx_g_window_items[rbx_taskbox_focus.index].hwnd);
        else
            rbx_hilite_hide();
    } else {
        rbx_hilite_hide();
    }
    taskbox_filter_show_line();
    if (rbx_g_toolbar_wnd)
        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
}

static void taskbox_filter_begin(void)
{
    rbx_tabbox_close();
    /* No IME while the query is typed: in Hangul mode the keys would come as
     * VK_PROCESSKEY and nothing would be typed. Latin letters are what the
     * exe names are spelt in; the context comes back when the filter ends. */
    if (rbx_g_taskbox_wnd)
        ImmAssociateContextEx(rbx_g_taskbox_wnd, NULL, 0);
    rbx_g_taskbox_filter_on = TRUE;
    rbx_g_taskbox_filter[0] = L'\0';
    taskbox_filter_move(0);
}

void rbx_taskbox_filter_end(void)
{
    if (!rbx_g_taskbox_filter_on)
        return;
    rbx_g_taskbox_filter_on = FALSE;
    rbx_g_taskbox_filter[0] = L'\0';
    if (rbx_g_taskbox_wnd)
        ImmAssociateContextEx(rbx_g_taskbox_wnd, NULL, IACE_DEFAULT);
    rbx_hilite_hide();
    if (rbx_g_toolbar_wnd)
        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    update_focus_message(-2, -2);
}

/* A key while the filter is on. FALSE leaves it to the taskbox: Alt's moves,
 * Ctrl's chords other than the filter's own, the function keys. */
static BOOL taskbox_filter_key(WPARAM w_param, LPARAM l_param)
{
    BOOL is_ctrl = (GetKeyState(VK_CONTROL) < 0);
    BOOL is_alt = (GetKeyState(VK_MENU) < 0);
    BOOL is_shift = (GetKeyState(VK_SHIFT) < 0);
    size_t len = wcslen(rbx_g_taskbox_filter);

    if (is_alt)
        return FALSE;
    if (is_ctrl) {
        if (w_param == 'F')
            return TRUE; /* already on */
        if (w_param == VK_BACK) {
            rbx_g_taskbox_filter[0] = L'\0';
            taskbox_filter_move(0);
            return TRUE;
        }
        return FALSE;
    }
    if (w_param >= VK_F1 && w_param <= VK_F24)
        return FALSE;

    switch (w_param) {
    case VK_SHIFT:
    case VK_CONTROL:
    case VK_MENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_CAPITAL:
        return FALSE;
    case VK_ESCAPE:
        rbx_taskbox_filter_end();
        return TRUE;
    case VK_BACK:
        if (len == 0) {
            rbx_taskbox_filter_end();
        } else {
            rbx_g_taskbox_filter[len - 1] = L'\0';
            taskbox_filter_move(0);
        }
        return TRUE;
    case VK_LEFT:
    case VK_UP:
        taskbox_filter_move(-1);
        return TRUE;
    case VK_RIGHT:
    case VK_DOWN:
        taskbox_filter_move(1);
        return TRUE;
    case VK_TAB:
        taskbox_filter_move(is_shift ? -1 : 1);
        return TRUE;
    case VK_RETURN: {
        int area = rbx_taskbox_focus.area, index = rbx_taskbox_focus.index;
        if (!rbx_taskbox_filter_item_matches(area, index))
            return TRUE; /* nothing matches: nothing to open */
        rbx_taskbox_filter_end();
        if (area == 0)
            activate_taskbar_item(index);
        else
            activate_toolbar_item(index);
        return TRUE;
    }
    default:
        break;
    }

    /* A character, as the keyboard layout spells it: keys reach the taskbox
     * as WM_SYSKEYDOWN when it is active without the focus, and then no
     * WM_CHAR follows, so the letter is read from the key here. */
    BYTE state[256];
    WCHAR chars[4];
    if (!GetKeyboardState(state))
        return TRUE;
    int n = ToUnicode((UINT)w_param, (UINT)((l_param >> 16) & 0xFF), state, chars, (int)RBX_ARRAYSIZE(chars), 0);
    if (n == 1 && iswprint(chars[0]) && len + 1 < RBX_ARRAYSIZE(rbx_g_taskbox_filter)) {
        rbx_g_taskbox_filter[len] = chars[0];
        rbx_g_taskbox_filter[len + 1] = L'\0';
        taskbox_filter_move(0);
    }
    return TRUE; /* typed or not, a key in the filter is not a grid key */
}

/* A bound taskbox function, by the name the settings file and `bind` use. */
/* A key that stands for a button: the focus moves there and the button runs.
 *
 * Both halves matter. Running the button without moving the focus would leave
 * the highlight sitting somewhere else while a list opened elsewhere on screen,
 * and the reader would have no idea which of the two the arrows now belong to. */
static void taskbox_choose_toolbar_button(int index)
{
    if (index < 0 || index >= rbx_toolbar_grid_buttons())
        return;

    rbx_taskbox_focus.area = 1;
    rbx_taskbox_focus.index = index;
    if (rbx_g_toolbar_wnd)
        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    update_focus_message(-2, -2);

    activate_toolbar_item(index);
}

static BOOL taskbox_run_key_action(HWND hwnd, int action)
{
    RbxKeyActionInfo info;
    if (!action || !rbx_key_action_info(action, &info))
        return FALSE;

    if (wcscmp(info.name, L"filter") != 0)
        rbx_taskbox_filter_end(); /* another function: the search is over */
    if (wcscmp(info.name, L"filter") == 0) {
        taskbox_filter_begin();
    } else if (wcscmp(info.name, L"settingslist") == 0) {
        taskbox_choose_toolbar_button(RBX_TOOL_ICON_SETTINGS);
    } else if (wcscmp(info.name, L"optionsmenu") == 0) {
        taskbox_choose_toolbar_button(RBX_TOOL_ICON_MENU);
    } else if (wcscmp(info.name, L"commandbox") == 0) {
        show_commandbox_window();
    } else if (wcscmp(info.name, L"notes") == 0) {
        show_note_list_window();
    } else if (wcscmp(info.name, L"clipboard") == 0) {
        rbx_clip_toggle_window();
    } else if (wcscmp(info.name, L"hide") == 0) {
        hide_taskbox(hwnd);
    } else {
        return FALSE;
    }
    return TRUE;
}

static void taskbox_sync_badge_peek(void)
{
    BOOL peek = (GetKeyState(VK_SHIFT) < 0) || (GetKeyState(VK_CONTROL) < 0) || (GetKeyState(VK_MENU) < 0);
    if (peek != rbx_g_badge_mod_peek) {
        rbx_g_badge_mod_peek = peek;
        if (rbx_g_toolbar_wnd && IsWindow(rbx_g_toolbar_wnd))
            InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    }
}

static LRESULT taskbox_controller_on_keydown(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    /* From here until the mouse actually moves, the pointer is not consulted:
     * it is sitting wherever it was left, and everything it would otherwise
     * say - open that icon's list, close this one, collapse the taskbox - would
     * be about a place the reader is no longer looking. */
    rbx_keyboard_mode_begin();
    taskbox_sync_badge_peek();

    /* The filter takes every key it wants before anything else may: before
     * the tab box's jump letters, the badges, the key table and WASD. */
    if (rbx_g_taskbox_filter_on && rbx_tabbox_is_open())
        rbx_taskbox_filter_end(); /* a list opened by the pointer: its keys are its own */
    if (rbx_g_taskbox_filter_on && taskbox_filter_key(w_param, l_param))
        return 0;

    /* The tab box has no focus of its own - it must not steal the keyboard on
     * a hover - so its keys are offered here first, before anything else can
     * claim them. Esc closes it and stops there, which is why the taskbox's
     * own Esc does not also fire. */
    if (rbx_tabbox_is_open() && rbx_tabbox_handle_key(w_param))
        return 0;

    int dx = 0, dy = 0;
    int move_step = SC(20);
    BOOL is_ctrl = (GetKeyState(VK_CONTROL) < 0);
    /* Do not infer Alt from WM_SYSKEYDOWN: when the window is active without
     * keyboard focus, plain keys also arrive as WM_SYSKEYDOWN, and treating
     * them as Alt turned arrow navigation into window moves. */
    BOOL is_alt = (GetKeyState(VK_MENU) < 0);
    BOOL is_shift = (GetKeyState(VK_SHIFT) < 0);

    /* Alt + 방향키/wasd: 현재 창 이동 (태스크 박스) */
    if (is_alt) {
        if (w_param == VK_LEFT || w_param == 'A')
            dx = -move_step;
        else if (w_param == VK_RIGHT || w_param == 'D')
            dx = move_step;
        else if (w_param == VK_UP || w_param == 'W')
            dy = -move_step;
        else if (w_param == VK_DOWN || w_param == 'S')
            dy = move_step;

        if (dx != 0 || dy != 0) {
            move_window_by_offset(hwnd, dx, dy);
            /* 이동 후에도 최소한 일부는 화면에 보이도록 보호 */
            ensure_window_visible(hwnd, L"taskbox");
            rbx_g_hover_check_armed = FALSE;
            GetCursorPos(&rbx_g_last_mouse_pos);
            return 0;
        }

        /* Alt + +/-: 투명도 조절 */
        if (w_param == VK_OEM_PLUS || w_param == VK_ADD) {
            update_taskbox_alpha(1);
            return 0;
        } else if (w_param == VK_OEM_MINUS || w_param == VK_SUBTRACT) {
            update_taskbox_alpha(-1);
            return 0;
        }
    }

    /* A chord the key table names beats the letters that merely duplicate an
     * arrow. Ctrl+WASD and Ctrl+arrows are two spellings of the same four grid
     * moves, so a function bound to Ctrl+S costs the reader nothing they cannot
     * still do with Ctrl+Down - while a table row that never fired because a
     * duplicate spelling ate it would be a key the settings window lists and
     * the program ignores. The arrows themselves are never in the table. */
    if (is_ctrl && !is_alt && taskbox_run_key_action(hwnd, rbx_key_lookup_now(RBX_KEYCTX_TASKBOX, (UINT)w_param)))
        return 0;

    /* Ctrl + +/-: 텍스트 글꼴 크기 조절, Ctrl + 방향키/wasd: 창 크기/그리드 조절 */
    if (is_ctrl) {
        int icon_size = taskbox_toolbar_icon_size();

        if (w_param == VK_OEM_PLUS || w_param == VK_ADD) {
            update_edit_font_size(1);
            return 0;
        } else if (w_param == VK_OEM_MINUS || w_param == VK_SUBTRACT) {
            update_edit_font_size(-1);
            return 0;
        } else if (w_param == VK_LEFT || w_param == 'A') {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            int border = rbx_box_band();
            int tb_width = (rc.right - rc.left) - border * 2;
            int cols = get_items_per_row(tb_width, icon_size);
            int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);

            if (tb_width > exact_tb_width + SC(5)) {
                /* Right padding exists, snap to current cols */
            } else if (cols > RBX_GRID_MIN_COLS) {
                cols--;
                exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
            }

            int new_w = exact_tb_width + border * 2;
            SetWindowPos(hwnd, NULL, 0, 0, new_w, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        } else if (w_param == VK_RIGHT || w_param == 'D') {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            int border = rbx_box_band();
            int tb_width = (rc.right - rc.left) - border * 2;
            int cols = get_items_per_row(tb_width, icon_size);
            cols++;
            int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
            int new_w = exact_tb_width + border * 2;
            SetWindowPos(hwnd, NULL, 0, 0, new_w, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        } else if (w_param == VK_UP || w_param == 'W') {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            int border = rbx_box_band();
            int tb_width = (rc.right - rc.left) - border * 2;
            int cols = get_items_per_row(tb_width, icon_size);
            int total_items = rbx_toolbar_grid_item_count();

            int current_rows = rbx_toolbar_rows_for_cols(cols);
            if (current_rows > 1) {
                while (cols < total_items) {
                    cols++;
                    int new_rows = rbx_toolbar_rows_for_cols(cols);
                    if (new_rows < current_rows)
                        break;
                }
                int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
                int new_w = exact_tb_width + border * 2;
                SetWindowPos(hwnd, NULL, 0, 0, new_w, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        } else if (w_param == VK_DOWN || w_param == 'S') {
            RECT rc;
            GetWindowRect(hwnd, &rc);
            int border = rbx_box_band();
            int tb_width = (rc.right - rc.left) - border * 2;
            int cols = get_items_per_row(tb_width, icon_size);
            int current_rows = rbx_toolbar_rows_for_cols(cols);
            while (cols > RBX_GRID_MIN_COLS) {
                cols--;
                int new_rows = rbx_toolbar_rows_for_cols(cols);
                if (new_rows > current_rows)
                    break;
            }

            int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
            int new_w = exact_tb_width + border * 2;
            SetWindowPos(hwnd, NULL, 0, 0, new_w, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
    }

    /* Shift and a label go straight to that icon, as if it had been clicked.
     * Shift is what keeps this out of the way of the bare-letter grid movement
     * (WASD) and of the bare C that opens the command box - the reason a
     * bare-letter scheme was tried and abandoned. Checked before those. */
    if (is_shift && !is_ctrl && !is_alt) {
        int task_index = rbx_task_badge_index((WCHAR)w_param);
        if (task_index >= 0 && task_index < rbx_g_window_count) {
            activate_taskbar_item(task_index);
            return 0;
        }
        /* The letters belong to the shortcuts, and to the same modifier: one
         * gesture for "go straight to that icon", whichever half of the grid it
         * lives in. */
        int shortcut_index = rbx_shortcut_badge_index((WCHAR)w_param);
        if (shortcut_index >= 0 && shortcut_index < rbx_g_shortcut_count) {
            activate_toolbar_item(RBX_SHORTCUT_BUTTON_ID(shortcut_index));
            return 0;
        }
    }

    /* The taskbox's named functions - the command box, the notes, the
     * clipboard, folding back into the floater. Everything above this line is
     * navigation or a badge, which is the grid's own language rather than a
     * function anyone would rebind; everything below it is the arrows.
     *
     * Shift+letter is read first, on purpose: it is how the twenty-seventh icon
     * is reached, and no chord in the table carries Shift. */
    if (taskbox_run_key_action(hwnd, rbx_key_lookup_now(RBX_KEYCTX_TASKBOX, (UINT)w_param)))
        return 0;
    if (msg == WM_SYSKEYDOWN)
        return DefWindowProcW(hwnd, msg, w_param, l_param);

    /* 탐색 및 선택 */
    {
        int icon_size = taskbox_toolbar_icon_size();

        RECT rc_toolbar;
        GetClientRect(rbx_g_toolbar_wnd, &rc_toolbar);

        /* The grid as it is laid out now; the arrows walk its cells. */
        RbxGrid grid;
        rbx_toolbar_grid(rc_toolbar.right, rc_toolbar.bottom, icon_size, &grid);
        int current_cell = rbx_calc_grid_cell(&grid, rbx_taskbox_focus.area, rbx_taskbox_focus.index);
        if (current_cell < 0)
            current_cell = 0;

        int direction = -1;
        BOOL changed = FALSE;

        /* On a button that holds a reading, PageUp/PageDown and Q/E are less and
         * more. Keys of their own rather than the sideways arrows: on the row
         * the arrows are how you get from one button to the next, and taking
         * them away on the three buttons that hold a value would mean the way
         * out of a button depended on which button you were standing on. Q and
         * E sit either side of W in the same hand position the grid already
         * uses, and PageUp/PageDown are what a value answers to everywhere
         * else.
         *
         * Only Vol, Mon and Alp claim the keys, so nothing else on the row
         * loses anything. */
        if (rbx_taskbox_focus.area == 1 && rbx_toolbar_builtin_has_value(rbx_taskbox_focus.index)) {
            short step = 0;
            if (w_param == VK_PRIOR || w_param == 'E')
                step = 1;
            else if (w_param == VK_NEXT || w_param == 'Q')
                step = -1;
            if (step != 0) {
                if (rbx_toolbar_value_wheel(rbx_taskbox_focus.index, (short)(step * WHEEL_DELTA)))
                    rbx_toolbar_value_announce(rbx_taskbox_focus.index);
                return 0;
            }
        }

        if (w_param == VK_LEFT || w_param == 'A') {
            direction = RBX_GRID_LEFT;
            changed = TRUE;
        } else if (w_param == VK_RIGHT || w_param == 'D') {
            direction = RBX_GRID_RIGHT;
            changed = TRUE;
        } else if (w_param == VK_UP || w_param == 'W') {
            direction = RBX_GRID_UP;
            changed = TRUE;
        } else if (w_param == VK_DOWN || w_param == 'S') {
            direction = RBX_GRID_DOWN;
            changed = TRUE;
        } else if (w_param == VK_F2) {
            if (rbx_g_floater_wnd)
                PostMessageW(rbx_g_floater_wnd, WM_RBUTTONUP, 0, 0);
        } else if (w_param == VK_SPACE) {
            if (rbx_taskbox_focus.area == 0)
                activate_taskbar_item(rbx_taskbox_focus.index);
            else
                activate_toolbar_item(rbx_taskbox_focus.index);
        } else if (w_param == VK_RETURN) {
            RECT rc_item;
            get_toolbar_item_rect(rbx_taskbox_focus.area, rbx_taskbox_focus.index, rc_toolbar.right, rc_toolbar.bottom,
                                  icon_size, &rc_item);
            PostMessageW(rbx_g_toolbar_wnd, WM_RBUTTONUP, 0, 0); // Send 0 for l_param to indicate keyboard trigger
        }

        if (changed) {
            /* One step, landing on an item: a step into the empty cells between
             * the groups goes on to the next icon that way (rbx_calc_grid_move). */
            int new_cell = rbx_calc_grid_move(&grid, current_cell, direction);
            int new_type = -1, new_index = -1;
            if (rbx_calc_grid_item(&grid, new_cell, &new_type, &new_index)) {
                rbx_taskbox_focus.area = new_type;
                rbx_taskbox_focus.index = new_index;
            }
            update_focus_message(-2, -2);

            /* The keyboard focus opens the tab box exactly as hovering does -
             * arriving at an icon is arriving at an icon, whichever way you
             * travelled - and closes it on anything else. */
            HWND tab_target = NULL;
            if (rbx_taskbox_focus.area == 0 && rbx_taskbox_focus.index >= 0 &&
                rbx_taskbox_focus.index < rbx_g_window_count) {
                HWND candidate = rbx_g_window_items[rbx_taskbox_focus.index].hwnd;
                /* The keyboard gets the outline too: arriving at an icon is
                 * arriving at an icon, whichever way you travelled. */
                rbx_hilite_show(candidate);
                if (rbx_tabs_enabled() && rbx_tabs_window_may_have_tabs(candidate))
                    tab_target = candidate;
            } else {
                rbx_hilite_hide();
            }
            /* A function button with a list of its own opens it on arrival
             * too. Pointing at Dir, Set or A/V opens it; landing on them with the
             * arrows is the same arrival, and a list that needed a second key
             * from the keyboard and none from the mouse would be two rules
             * where there is one. */
            int list_button = -1;
            if (rbx_taskbox_focus.area == 1 && taskbox_button_box_opens_on_arrival(rbx_taskbox_focus.index))
                list_button = rbx_taskbox_focus.index;

            if (tab_target) {
                RECT rc_item;
                get_toolbar_item_rect(0, rbx_taskbox_focus.index, rc_toolbar.right, rc_toolbar.bottom, icon_size,
                                      &rc_item);
                MapWindowPoints(rbx_g_toolbar_wnd, NULL, (POINT *)&rc_item, 2);
                rbx_tabbox_open(tab_target, &rc_item);
            } else if (list_button >= 0) {
                RECT anchor;
                if (taskbox_toolbar_button_screen_rect(list_button, &anchor))
                    taskbox_open_box_for_button(list_button, &anchor);
            } else if (rbx_tabbox_is_open()) {
                rbx_tabbox_close();
            }
        }

        InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    }
    return 0;
}

static BOOL taskbox_forward_floater_command(UINT cmd, WPARAM w_param, LPARAM l_param)
{
    if (cmd != RBX_IDM_ABOUT && cmd != RBX_IDM_RESET_ALL)
        return FALSE;

    if (rbx_g_floater_wnd)
        SendMessage(rbx_g_floater_wnd, WM_COMMAND, w_param, l_param);
    return TRUE;
}

static BOOL taskbox_dispatch_font_command(UINT cmd)
{
    if (cmd == RBX_IDM_FONT_UP) {
        update_edit_font_size(1);
        return TRUE;
    }
    if (cmd == RBX_IDM_FONT_DOWN) {
        update_edit_font_size(-1);
        return TRUE;
    }
    return FALSE;
}

static LRESULT taskbox_controller_on_command(HWND hwnd, WPARAM w_param, LPARAM l_param)
{
    UINT cmd = LOWORD(w_param);
    BOOL handled = taskbox_forward_floater_command(cmd, w_param, l_param) || taskbox_dispatch_font_command(cmd);

    if (taskbox_handle_audio_menu_command(cmd)) {
        return 0;
    }

    if (!handled && cmd == RBX_IDM_CLOSE_APP) {
        if (rbx_g_floater_wnd) {
            DestroyWindow(rbx_g_floater_wnd);
        }
    }
    return DefWindowProcW(hwnd, WM_COMMAND, w_param, l_param);
}
static LRESULT taskbox_controller_on_destroy(HWND hwnd)
{
    rbx_g_taskbox_highlight_ticks = 0;
    KillTimer(hwnd, RBX_TIMER_HIGHLIGHT);
    KillTimer(hwnd, RBX_TIMER_TASKBOX_REFRESH);
    KillTimer(hwnd, RBX_TIMER_HOVER_CHECK);

    /* GDI 전역 리소스(font, brush) 및 전역 툴팁은 wWinMain의 cleanup_finish에서 안전하게 일괄 해제하므로 여기서
     * 삭제하지 않음 */

    for (int i = 0; i < rbx_g_shortcut_count; i++) {
        release_shortcut_item_icon(&rbx_g_shortcuts[i]);
    }
    for (int i = 0; i < rbx_g_window_count; i++) {
        release_window_item_icon(&rbx_g_window_items[i]);
    }
    /* 전역 종료는 floater_proc에서 처리하므로 주석 처리 */
    /* PostQuitMessage(0); */
    return 0;
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    static RbxTaskboxLayoutState layout_state = {{0, 0, 0, 0}};

    switch (msg) {
    /* WM_DISPLAYCHANGE is handled once, by the floater, for the whole process. */
    case WM_DPICHANGED: {
        /* The floater/taskbox pair is co-located, so it owns the process scale. */
        rbx_update_scale_from_dpi(LOWORD(w_param));
        rbx_apply_dpi_suggested_rect(hwnd, l_param);
        release_font_handle(&rbx_g_toolbar_btn_font, FALSE);
        update_layout(hwnd);
        rbx_taskbox_invalidate(TRUE);
        if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
            release_font_handle(&rbx_g_floater_time_font, FALSE);
            release_font_handle(&rbx_g_floater_date_font, FALSE);
            update_floater_layout(rbx_g_floater_wnd);
            InvalidateRect(rbx_g_floater_wnd, NULL, TRUE);
        }
        return 0;
    }
    case WM_ACTIVATE: {
        if (LOWORD(w_param) == WA_INACTIVE && rbx_g_badge_mod_peek) {
            rbx_g_badge_mod_peek = FALSE;
            if (rbx_g_toolbar_wnd && IsWindow(rbx_g_toolbar_wnd))
                InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (!should_refresh_theme_on_setting_change(l_param)) {
            break;
        }
        /* fallthrough */
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED: {
        refresh_theme_surfaces(hwnd);
        rbx_theme_settle_later();
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)l_param;
        mmi->ptMinTrackSize.x = SC(RBX_MIN_WINDOW_WIDTH);
        mmi->ptMinTrackSize.y = SC(RBX_MIN_WINDOW_HEIGHT);
        return 0;
    }
    case WM_CREATE:
        return taskbox_controller_on_create(hwnd);
    case WM_MOUSEWHEEL: {
        if (GetKeyState(VK_MENU) < 0) {
            /* Alt 키가 눌린 상태에서만 투명도 조절 실행 */
            short delta = (short)HIWORD(w_param);
            update_taskbox_alpha(delta > 0 ? 1 : -1);
        } else {
            /* Alt 키가 없으면 태스크바 창으로 메시지를 전달하여 창 전체에서 스크롤 가능하게 함 */
            /* Ctrl+휠(크기조절) 메시지도 태스크바 창에서 처리되도록 전달됨 */
            SendMessageW(rbx_g_toolbar_wnd, WM_MOUSEWHEEL, w_param, l_param);
        }
        return 0;
    }
    case WM_NOTIFY: {
        /* ListView 관련 통지 제거됨 */
        break;
    }
    case WM_ENTERSIZEMOVE: {
        rbx_g_in_sizemove = TRUE;
        GetWindowRect(hwnd, &layout_state.sizemove_start_rect);
        return DefWindowProcW(hwnd, msg, w_param, l_param);
    }
    case WM_EXITSIZEMOVE: {
        rbx_g_in_sizemove = FALSE;
        RECT rc = {0};
        GetWindowRect(hwnd, &rc);

        int dw = (rc.right - rc.left) -
                 (layout_state.sizemove_start_rect.right - layout_state.sizemove_start_rect.left);
        int dh = (rc.bottom - rc.top) -
                 (layout_state.sizemove_start_rect.bottom - layout_state.sizemove_start_rect.top);

        int icon_size = taskbox_toolbar_icon_size();
        int border = rbx_box_band();

        int total_items = rbx_toolbar_grid_item_count();

        int cols;
        if (ABS(dh) > ABS(dw)) {
            cols = taskbox_cols_from_height(rc.bottom - rc.top, icon_size, border, total_items);
        } else {
            int tb_width = (rc.right - rc.left) - border * 2;
            cols = get_items_per_row(tb_width, icon_size);
        }
        if (cols <= 0)
            cols = 1;

        int exact_tb_width = rbx_snap_width_for_cols(cols, icon_size);
        int new_w = exact_tb_width + border * 2;

        SetWindowPos(hwnd, NULL, 0, 0, new_w, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        update_layout(hwnd); /* Will trigger snap exact height */
        GetWindowRect(hwnd, &rc);
        save_taskbox_geometry_config(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        if (rbx_g_floater_wnd) {
            SetWindowPos(rbx_g_floater_wnd, NULL, rc.left, rc.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            save_floater_geometry_config(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        }
        return 0;
    }
    /* Posted by the mouse hook when a right-click landed on some window's
     * maximize button. Handled here, on the ordinary message loop, because the
     * hook itself must never run a modal loop. */
    /* Logging off or shutting down. The process is about to be ended for us,
     * and Windows would take the hook out either way - but this is an exit we
     * can still run code on, so we take it out ourselves. */
    case WM_ENDSESSION:
        if (w_param)
            rbx_caphook_shutdown();
        return 0;

    case RBX_MSG_CAPTION_MENU:
        rbx_caphook_show_menu(hwnd, (HWND)w_param);
        return 0;

    case WM_TIMER:
        if (w_param == RBX_TIMER_TASKBOX_REFRESH) {
            if (IsWindowVisible(hwnd) && !rbx_g_menu_active) {
                /* Idle status line falls back to the clock, which then reads
                 * the same every second until the minute rolls over. */
                rbx_update_status_clock();
                refresh_window_list(FALSE);
                /* Keep the DDC/CI brightness cache warm off the paint path.
                 * Sparingly: a DDC/CI read is a blocking I2C transaction on the
                 * UI thread, up to hundreds of milliseconds on slow firmware.
                 * The app's own setters stamp the cache immediately, so this
                 * only exists to notice outside changes - the Windows slider,
                 * the monitor's buttons - and once a minute is enough for that. */
                static int brightness_refresh_ticks = 0;
                if (++brightness_refresh_ticks >= 60) {
                    brightness_refresh_ticks = 0;
                    rbx_refresh_brightness_cache();
                }
            }
        } else if (w_param == RBX_TIMER_HIGHLIGHT) {
            rbx_g_taskbox_highlight_ticks--;
            if (rbx_g_taskbox_highlight_ticks <= 0) {
                KillTimer(hwnd, RBX_TIMER_HIGHLIGHT);
            }
            rbx_taskbox_invalidate(FALSE); /* the toolbar and the status line flash too */
            if (rbx_g_edit_msg_wnd) /* and the status line's edge, which is not client area */
                RedrawWindow(rbx_g_edit_msg_wnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        } else if (w_param == RBX_TIMER_HOVER_CHECK) {
            /* The one place that watches the pointer on a clock, so the one
             * place that can notice it has started moving again. */
            rbx_keyboard_mode_check_pointer();
            if (IsWindowVisible(hwnd) && !rbx_g_menu_active && GetCapture() == NULL && !rbx_g_in_sizemove &&
                !rbx_g_keyboard_mode) {
                POINT pt;
                GetCursorPos(&pt);
                RECT rc;
                GetWindowRect(hwnd, &rc);
                if (!rbx_g_hover_check_armed) {
                    if (PtInRect(&rc, pt)) {
                        rbx_g_hover_check_armed = TRUE;
                    } else if (rbx_g_last_mouse_pos.x != -1 && (pt.x != rbx_g_last_mouse_pos.x || pt.y != rbx_g_last_mouse_pos.y)) {
                        rbx_g_hover_check_armed = TRUE;
                    }
                }
                
                /* The tab box counts as inside: the pointer travelling from an
                 * icon onto the list it just opened must not read as leaving,
                 * and the box closes itself when the pointer is on neither. */
                BOOL inside = PtInRect(&rc, pt);
                if (!inside && rbx_avbox_is_open()) {
                    inside = TRUE;
                }
                if (!inside && rbx_tabbox_is_open()) {
                    RECT box;
                    if (GetWindowRect(rbx_tabbox_window(), &box) && PtInRect(&box, pt))
                        inside = TRUE;
                }
                if (rbx_tabbox_is_open() && !inside)
                    rbx_tabbox_close();

                /* Collapse to the floater only after the cursor has stayed outside
                 * for 0.5s (re-checked every 100ms tick); coming back inside resets
                 * the count so a brief exit doesn't collapse the taskbox. */
                if (rbx_g_hover_check_armed && !rbx_g_taskbox_pinned) {
                    if (!inside) {
                        s_hover_outside_ticks++;
                        if (s_hover_outside_ticks >= 5) {
                            hide_taskbox(hwnd);
                        }
                    } else {
                        s_hover_outside_ticks = 0;
                    }
                } else {
                    s_hover_outside_ticks = 0;
                }
            }
        }
        return 0;
    case WM_PAINT:
        return taskbox_controller_on_paint(hwnd);
    case WM_NCHITTEST: {
        POINT pt = {GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)};
        ScreenToClient(hwnd, &pt);
        RECT rc;
        GetClientRect(hwnd, &rc);
        int border = rbx_box_band();

        if (pt.x < border && pt.y < border)
            return HTTOPLEFT;
        if (pt.x >= rc.right - border && pt.y < border)
            return HTTOPRIGHT;
        if (pt.x < border && pt.y >= rc.bottom - border)
            return HTBOTTOMLEFT;
        if (pt.x >= rc.right - border && pt.y >= rc.bottom - border)
            return HTBOTTOMRIGHT;
        if (pt.y < border)
            return HTTOP;
        if (pt.y >= rc.bottom - border)
            return HTBOTTOM;
        if (pt.x < border)
            return HTLEFT;
        if (pt.x >= rc.right - border)
            return HTRIGHT;

        return HTCAPTION; /* 그 외 모든 클라이언트 영역은 드래그 가능하게 */
    }
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
        return taskbox_controller_on_keydown(hwnd, msg, w_param, l_param);
    case WM_SYSKEYUP:
    case WM_KEYUP:
        taskbox_sync_badge_peek();
        return 0;
    case WM_COMMAND:
        return taskbox_controller_on_command(hwnd, w_param, l_param);
    case WM_SIZE: {
        update_layout(hwnd);
        rbx_taskbox_invalidate(TRUE); /* 외곽선 다시 그리기 */
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        /* fallthrough */
    case WM_CTLCOLORLISTBOX: {
        HDC hdc_static = (HDC)w_param;

        /* 하이라이트 중에는 깜빡임 배경 유지 (브러시는 캐싱하여 GDI 누수 방지) */
        if (rbx_g_taskbox_highlight_ticks > 0 && (rbx_g_taskbox_highlight_ticks % 2 != 0)) {
            const RbxUiPalette *pal = rbx_ui_widget_palette();
            SetTextColor(hdc_static, pal->honey_fg);
            SetBkMode(hdc_static, OPAQUE);
            SetBkColor(hdc_static, pal->honey);
            HBRUSH hbr = rbx_cached_solid_brush(pal->honey);
            return hbr ? (LRESULT)hbr : (LRESULT)GetStockObject(BLACK_BRUSH);
        }

        if ((HWND)l_param == rbx_g_edit_msg_wnd &&
            (rbx_g_status_is_welcome || (GetTickCount64() - rbx_g_edit_msg_tick >= RBX_STATUS_CLOCK_IDLE_MS))) {
            const RbxUiPalette *pal = rbx_ui_widget_palette();
            SetTextColor(hdc_static, pal->muted);
            SetBkMode(hdc_static, OPAQUE);
            SetBkColor(hdc_static, pal->bg);
            HBRUSH hbr = rbx_cached_solid_brush(pal->bg);
            return hbr ? (LRESULT)hbr : (LRESULT)GetStockObject(BLACK_BRUSH);
        }

        return rbx_on_ctlcolor_edit(hdc_static);
    }
    case WM_DESTROY:
        return taskbox_controller_on_destroy(hwnd);
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}
