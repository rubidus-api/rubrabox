#include "rbx_common.h"
#include "rbx_utils.h"
#include "rbx_config.h"
#include "widgets/rbx_clip.h"
#include "widgets/rbx_settings.h"
#include "widgets/rbx_tabbox.h"
#include "widgets/rbx_avbox.h"
#include "widgets/rbx_hilite.h"
#include "rbx_tabs.h"
#include "rbx_caphook.h"
#include "rbx_options.h"
#include "rbx_clock.h"
#include "rbx_keys.h"
#include "rbx_hpkeys.h"
#include "rbx_recdev.h"
#include "rbx_glyph.h"

/* =========================================================================
 * 창 클래스 등록 기능 (Window Class Registration)
 * ========================================================================= */
void show_about_window(void);

static BOOL register_app_window_class(HINSTANCE instance, const WindowClassSpec *spec, HICON icon_large,
                                      HICON icon_small)
{
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = spec->style;
    wc.lpfnWndProc = spec->wnd_proc;
    wc.hInstance = instance;
    wc.lpszClassName = spec->class_name;
    wc.hCursor = LoadCursorW(NULL, spec->cursor_id ? spec->cursor_id : IDC_ARROW);
    wc.hbrBackground = spec->background;
    wc.hIcon = icon_large;
    wc.hIconSm = icon_small;

    if (!RegisterClassExW(&wc)) {
        DWORD err = GetLastError();
        if (err != ERROR_CLASS_ALREADY_EXISTS) {
            MessageBoxW(NULL, spec->fail_message, L"RubraBox", MB_ICONERROR);
            return FALSE;
        }
    }
    return TRUE;
}

static BOOL register_app_window_classes(HINSTANCE instance, HICON icon_large, HICON icon_small)
{
    const WindowClassSpec specs[] = {
        {RBX_CLASS_FLOATER_WIDGET, floater_proc, rbx_g_main_bg_brush, L"Failed to register floater class.", 0, NULL},
        {RBX_CLASS_ABOUT, about_proc, rbx_g_main_bg_brush, L"Failed to register about class.", 0, NULL},
        {RBX_CLASS_TASKBOX, window_proc, rbx_g_main_bg_brush, L"Failed to register taskbox class.", 0, NULL},
        {RBX_CLASS_MONITOR, monitor_wnd_proc, (HBRUSH)GetStockObject(BLACK_BRUSH),
         L"Failed to register monitor class.", 0, NULL},
        {RBX_CLASS_COMMANDBOX, commandbox_proc, rbx_g_main_bg_brush, L"Failed to register commandbox class.", 0, NULL},
        {RBX_CLASS_TOOLBAR, toolbar_proc, NULL, L"Failed to register toolbar class.", CS_HREDRAW | CS_VREDRAW,
         IDC_HAND},
        {RBX_CLASS_NOTE_LIST, note_list_proc, rbx_g_main_bg_brush, L"Failed to register note list class.", 0, NULL},
        {RBX_CLASS_NOTE_EDIT, note_edit_proc, rbx_g_main_bg_brush, L"Failed to register note editor class.", 0, NULL},
        {RBX_CLASS_CLIP, clip_wnd_proc, rbx_g_main_bg_brush, L"Failed to register clipboard class.", 0, NULL},
        {RBX_CLASS_TABBOX, tabbox_proc, rbx_g_main_bg_brush, L"Failed to register tab box class.", 0, NULL},
        {RBX_CLASS_AVBOX, avbox_proc, rbx_g_main_bg_brush, L"Failed to register A/V box class.", 0, NULL},
        {RBX_CLASS_SETTINGS, settings_wnd_proc, rbx_g_main_bg_brush, L"Failed to register settings class.", 0,
         NULL},
    };

    for (int i = 0; i < (int)RBX_ARRAYSIZE(specs); ++i) {
        if (!register_app_window_class(instance, &specs[i], icon_large, icon_small)) {
            return FALSE;
        }
    }
    return TRUE;
}

static void unregister_app_window_classes(HINSTANCE instance)
{
    const WCHAR *classes[] = {
        RBX_CLASS_FLOATER_WIDGET, RBX_CLASS_ABOUT,     RBX_CLASS_TASKBOX,   RBX_CLASS_MONITOR, RBX_CLASS_COMMANDBOX,
        RBX_CLASS_TOOLBAR,        RBX_CLASS_NOTE_LIST, RBX_CLASS_NOTE_EDIT, RBX_CLASS_CLIP,
        RBX_CLASS_TABBOX,        RBX_CLASS_AVBOX,     RBX_CLASS_SETTINGS,
    };

    for (int i = 0; i < (int)RBX_ARRAYSIZE(classes); ++i) {
        if (!UnregisterClassW(classes[i], instance)) {
            DWORD err = GetLastError();
            if (err != ERROR_CLASS_DOES_NOT_EXIST) {
                /* Ignore cleanup noise; class teardown happens at process exit anyway. */
            }
        }
    }
}

static void store_pending_command_line(LPCWSTR cmd_line)
{
    if (!cmd_line || !cmd_line[0]) {
        return;
    }

    if (FAILED(StringCchCopyW(rbx_g_pending_command_line, RBX_ARRAYSIZE(rbx_g_pending_command_line), cmd_line))) {
        rbx_g_pending_command_line[0] = L'\0';
        rbx_g_has_pending_command_line = FALSE;
        return;
    }

    rbx_g_has_pending_command_line = TRUE;
}

static BOOL cli_arg_equals(LPCWSTR arg, LPCWSTR long_name, LPCWSTR short_name)
{
    return arg && ((long_name && lstrcmpiW(arg, long_name) == 0) || (short_name && lstrcmpiW(arg, short_name) == 0));
}

static RbxCliAction parse_cli_action(LPCWSTR cmd_line)
{
    int argc = 0;
    LPWSTR *argv = NULL;
    RbxCliAction action = RBX_CLI_ACTION_DEFAULT;

    if (!cmd_line || !cmd_line[0]) {
        return RBX_CLI_ACTION_DEFAULT;
    }

    argv = CommandLineToArgvW(cmd_line, &argc);
    if (!argv) {
        return RBX_CLI_ACTION_DEFAULT;
    }

    for (int i = 0; i < argc; ++i) {
        LPCWSTR arg = argv[i];
        if (cli_arg_equals(arg, L"--show", L"/show")) {
            action = RBX_CLI_ACTION_SHOW;
            break;
        }
        if (cli_arg_equals(arg, L"--hide", L"/hide")) {
            action = RBX_CLI_ACTION_HIDE;
            break;
        }
        if (cli_arg_equals(arg, L"--toggle", L"/toggle")) {
            action = RBX_CLI_ACTION_TOGGLE;
            break;
        }
        if (cli_arg_equals(arg, L"--about", L"/about")) {
            action = RBX_CLI_ACTION_ABOUT;
            break;
        }
        if (cli_arg_equals(arg, L"--exit", L"/exit") || cli_arg_equals(arg, L"--quit", L"/quit")) {
            action = RBX_CLI_ACTION_EXIT;
            break;
        }
        if (cli_arg_equals(arg, L"--help", L"/help") || cli_arg_equals(arg, L"-h", L"/?")) {
            action = RBX_CLI_ACTION_HELP;
            break;
        }
    }

    LocalFree(argv);
    return action;
}

static void show_taskbox_from_cli(void)
{
    if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
        SendMessageW(rbx_g_floater_wnd, WM_HOTKEY, 1, 0);
    }
}

static BOOL dispatch_cli_action(RbxCliAction action)
{
    switch (action) {
    case RBX_CLI_ACTION_SHOW:
        show_taskbox_from_cli();
        return TRUE;
    case RBX_CLI_ACTION_HIDE:
        if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
            hide_taskbox(rbx_g_taskbox_wnd);
        }
        return TRUE;
    case RBX_CLI_ACTION_TOGGLE:
        if (rbx_g_taskbox_wnd && IsWindowVisible(rbx_g_taskbox_wnd)) {
            hide_taskbox(rbx_g_taskbox_wnd);
        } else {
            show_taskbox_from_cli();
        }
        return TRUE;
    case RBX_CLI_ACTION_ABOUT:
        show_about_window();
        return TRUE;
    case RBX_CLI_ACTION_EXIT:
        if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
            PostMessageW(rbx_g_floater_wnd, WM_COMMAND, RBX_IDM_CLOSE_APP, 0);
        }
        return TRUE;
    case RBX_CLI_ACTION_HELP:
        MessageBoxW(NULL,
                    L"RubraBox command line options:\r\n\r\n"
                    L"  --show     Show the taskbox\r\n"
                    L"  --hide     Hide the taskbox\r\n"
                    L"  --toggle   Toggle the taskbox\r\n"
                    L"  --about    Show the About window\r\n"
                    L"  --exit     Exit the running instance\r\n"
                    L"  --help     Show this help",
                    L"RubraBox", MB_OK | MB_ICONINFORMATION);
        return TRUE;
    case RBX_CLI_ACTION_DEFAULT:
    default:
        return FALSE;
    }
}

static BOOL dispatch_pending_command_line(void)
{
    RbxCliAction action;

    if (!rbx_g_has_pending_command_line || !rbx_g_pending_command_line[0]) {
        return FALSE;
    }

    action = parse_cli_action(rbx_g_pending_command_line);
    rbx_g_pending_command_line[0] = L'\0';
    rbx_g_has_pending_command_line = FALSE;
    return dispatch_cli_action(action);
}

static BOOL forward_command_line_to_instance(HWND existing_wnd, LPCWSTR cmd_line)
{
    COPYDATASTRUCT cds;

    if (!existing_wnd || !IsWindow(existing_wnd) || !cmd_line || !cmd_line[0]) {
        return FALSE;
    }

    cds.dwData = RBX_COPYDATA_COMMAND_LINE;
    cds.cbData = (DWORD)((wcslen(cmd_line) + 1) * sizeof(WCHAR));
    cds.lpData = (PVOID)cmd_line;
    return SendMessageW(existing_wnd, WM_COPYDATA, 0, (LPARAM)&cds) != 0;
}

LRESULT handle_copydata_command_line(const COPYDATASTRUCT *cds)
{
    if (!cds || cds->dwData != RBX_COPYDATA_COMMAND_LINE || !cds->lpData || cds->cbData < sizeof(WCHAR)) {
        return FALSE;
    }

    /* Payloads from foreign processes are not guaranteed NUL-terminated within cbData. */
    if (FAILED(StringCchCopyNW(rbx_g_pending_command_line, RBX_ARRAYSIZE(rbx_g_pending_command_line),
                               (LPCWSTR)cds->lpData, cds->cbData / sizeof(WCHAR)))) {
        rbx_g_pending_command_line[0] = L'\0';
        rbx_g_has_pending_command_line = FALSE;
        return FALSE;
    }

    rbx_g_has_pending_command_line = TRUE;
    return dispatch_pending_command_line();
}

static void request_existing_instance_activation(LPCWSTR cmd_line)
{
    HWND existing_wnd = FindWindowW(RBX_CLASS_FLOATER_WIDGET, NULL);
    RbxCliAction action = parse_cli_action(cmd_line);
    if (!existing_wnd) {
        return;
    }

    if (cmd_line && cmd_line[0]) {
        forward_command_line_to_instance(existing_wnd, cmd_line);
    }

    if (action != RBX_CLI_ACTION_DEFAULT) {
        return;
    }

    if (IsIconic(existing_wnd)) {
        ShowWindow(existing_wnd, SW_RESTORE);
    }

    SetForegroundWindow(existing_wnd);
    PostMessageW(existing_wnd, WM_HOTKEY, 1, 0);
}











/* 창이 화면을 벗어났는지 확인하고 0,0으로 복구 */
void ensure_window_visible(HWND hwnd, const WCHAR *section)
{
    /* A NULL section means "clamp but do not remember": windows that keep no
     * saved geometry still have to land somewhere the reader can see. */
    if (!IsWindow(hwnd))
        return;
    RECT rc = {0};
    if (!GetWindowRect(hwnd, &rc))
        return;

    HMONITOR monitor_handle = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    SecureZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(monitor_handle, &mi)) {
        /* 가장 가까운 모니터의 작업 영역(Work Area) 안으로 클램프. 절대 (0,0)으로
         * 스냅하면 음수 좌표 멀티모니터 배치에서 주 모니터로 점프해 버린다.
         * floater 만은 모니터 전체: 작업 표시줄 위에도 놓일 수 있다(R1.5). */
        const RECT *area = (hwnd == rbx_g_floater_wnd) ? &mi.rcMonitor : &mi.rcWork;
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int x = rc.left;
        int y = rc.top;
        if (x + w > area->right)
            x = area->right - w;
        if (y + h > area->bottom)
            y = area->bottom - h;
        if (x < area->left)
            x = area->left;
        if (y < area->top)
            y = area->top;
        if (x != rc.left || y != rc.top) {
            SetWindowPos(hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (section)
                save_window_geometry_config(section, x, y, w, h);
        }
    }
}










/* The floater starts on the monitor under the pointer: a saved place on
 * another monitor, or on none (a monitor unplugged since), would leave it where
 * the reader is not looking. rbx_calc_startup_place has the rules. Runs before
 * the window exists, so the DPI picked next is the target monitor's. */
static void place_floater_for_startup(int *x, int *y, int w, int h)
{
    POINT cursor;
    if (!GetCursorPos(&cursor))
        return;
    MONITORINFO cursor_mi;
    SecureZeroMemory(&cursor_mi, sizeof(cursor_mi));
    cursor_mi.cbSize = sizeof(cursor_mi);
    if (!GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &cursor_mi))
        return;

    RECT home_rc = {*x, *y, *x + w, *y + h};
    HMONITOR home_monitor = MonitorFromRect(&home_rc, MONITOR_DEFAULTTONULL);
    MONITORINFO home_mi;
    SecureZeroMemory(&home_mi, sizeof(home_mi));
    home_mi.cbSize = sizeof(home_mi);
    BOOL visible = home_monitor && GetMonitorInfoW(home_monitor, &home_mi);
    if (!visible)
        home_mi.rcMonitor = cursor_mi.rcMonitor;

    /* Whole monitors, not work areas: the floater may sit on the taskbar
     * (R1.5), and one left there stays there. A floater lost off every monitor
     * is still centred - on the monitor, which is near enough the work area's
     * centre. */
    RbxBox home = {home_rc.left, home_rc.top, home_rc.right, home_rc.bottom};
    RbxBox home_work = {home_mi.rcMonitor.left, home_mi.rcMonitor.top, home_mi.rcMonitor.right,
                       home_mi.rcMonitor.bottom};
    RbxBox cursor_work = {cursor_mi.rcMonitor.left, cursor_mi.rcMonitor.top, cursor_mi.rcMonitor.right,
                         cursor_mi.rcMonitor.bottom};
    RbxBox placed = rbx_calc_startup_place(home, visible, home_work, cursor_work);
    if (placed.left != *x || placed.top != *y) {
        *x = placed.left;
        *y = placed.top;
        save_window_geometry_config(L"floater", *x, *y, w, h);
    }
}

/* 증분 업데이트: 순서 고정 및 스마트 리프레시 */

/* taskbar_proc removed */








int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev_instance, LPWSTR cmd_line, int cmd_show)
{
    HRESULT co_hr;
    BOOL com_initialized = FALSE;
    HANDLE mutex = NULL;
    HICON icon_large = NULL;
    HICON icon_small = NULL;
    int exit_code = 0;

    (void)prev_instance;
    (void)cmd_line;
    (void)cmd_show;

    /* DPI awareness must be set before UI/DC related work. */
    SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);

    co_hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    com_initialized = SUCCEEDED(co_hr);

    /* The elevated half of HP Fn Keys: it does its one job and exits, before
     * the mutex, so it is never mistaken for a second instance. */
    {
        int hp_exit = rbx_hpkeys_cli(cmd_line);
        if (hp_exit >= 0) {
            exit_code = hp_exit;
            goto cleanup_finish;
        }
        /* The same for the recorder's clock: the elevated copy sets it and
         * exits, so the running program never holds the rights. */
        int clock_exit = rbx_recdev_cli(cmd_line);
        if (clock_exit >= 0) {
            exit_code = clock_exit;
            goto cleanup_finish;
        }
    }

    /* 단일 인스턴스 실행 보장 (Mutex 사용) */
    mutex = CreateMutexW(NULL, TRUE, RBX_SINGLE_INSTANCE_MUTEX_NAME);
    if (!mutex) {
        exit_code = 1;
        goto cleanup_finish;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        request_existing_instance_activation(cmd_line);
        goto cleanup_finish;
    }

    init_paths();
    load_colors_config();
    rbx_document_pages_load(); /* the note, clipboard and command box colours and opacity */
    init_color_scheme();
    update_theme_colors();

    /* DPI 스케일 계산 */
    HDC screen_dc = GetDC(NULL);
    if (screen_dc) {
        int dpi_x = GetDeviceCaps(screen_dc, LOGPIXELSX);
        ReleaseDC(NULL, screen_dc);
        if (dpi_x > 0)
            rbx_g_scale_factor = dpi_x / 96.0;
    }

    /* 초기 값들에 DPI 배율 적용 */

    INITCOMMONCONTROLSEX icex;
    icex.dwSize = sizeof(icex);
    icex.dwICC = ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icex);

    /* Extract icons first to share across classes */
    icon_large = (HICON)LoadImageW(instance, MAKEINTRESOURCE(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                   GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    icon_small = (HICON)LoadImageW(instance, MAKEINTRESOURCE(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    if (!rbx_g_main_bg_brush)
        rbx_g_main_bg_brush = CreateSolidBrush(RBX_CLICKABLE_BG);
    if (!register_app_window_classes(instance, icon_large, icon_small)) {
        exit_code = 1;
        goto cleanup_finish;
    }

    store_pending_command_line(cmd_line);

    int fx, fy, fw, fh, tx, ty, tw, th;
    load_config(L"floater", &fx, &fy, &fw, &fh, 100, 100, SC(80), SC(55));
    load_config(L"taskbox", &tx, &ty, &tw, &th, 200, 200, SC(RBX_WINDOW_WIDTH), SC(RBX_WINDOW_HEIGHT));

    place_floater_for_startup(&fx, &fy, fw, fh);

    /* Refine the startup scale from the monitor the floater will appear on; the
     * primary-monitor value above only seeded the config defaults. */
    POINT floater_origin = {fx, fy};
    HMONITOR startup_monitor = MonitorFromPoint(floater_origin, MONITOR_DEFAULTTONEAREST);
    UINT startup_dpi_x = 96;
    UINT startup_dpi_y = 96;
    if (SUCCEEDED(GetDpiForMonitor(startup_monitor, MDT_EFFECTIVE_DPI, &startup_dpi_x, &startup_dpi_y))) {
        rbx_update_scale_from_dpi(startup_dpi_x);
    }
    rbx_g_floater_alpha = (BYTE)get_alpha_config(L"floater", 204);
    rbx_g_taskbox_alpha = (BYTE)get_alpha_config(L"taskbox", 204);
    rbx_g_commandbox_alpha = (BYTE)get_alpha_config(L"commandbox", 204);
    load_font_name_config();
    load_floater_font_config();
    load_floater_stats_config();
    rbx_options_load();
    rbx_clock_load_config();
    rbx_keys_load();
    load_taskbox_font_config();

    rbx_g_floater_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_APPWINDOW, RBX_CLASS_FLOATER_WIDGET,
                                       L"RubraBox", WS_POPUP | WS_VISIBLE, fx, fy, fw, fh, NULL, NULL, instance,
                                       NULL);
    if (!rbx_g_floater_wnd) {
        MessageBoxW(NULL, L"Failed to create floater window.", L"RubraBox", MB_ICONERROR);
        exit_code = 1;
        goto cleanup_finish;
    }

    /* The size the layout settled on can differ from the saved one. */
    ensure_window_visible(rbx_g_floater_wnd, L"floater");

    register_global_hotkey(rbx_g_floater_wnd, TRUE);

    /* WS_CLIPCHILDREN: the toolbar covers everything inside the frame, so the
     * taskbox's own paint is only the frame. Without it every full repaint of
     * the taskbox (one every five seconds, see the floater's revalidation)
     * filled the toolbar's area with background, and the icons were gone until
     * the toolbar painted again. */
    rbx_g_taskbox_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, RBX_CLASS_TASKBOX,
                                       L"RubraBox Taskbox",
                                       WS_POPUP | WS_CLIPCHILDREN, tx, ty, tw, th, NULL, NULL, instance, NULL);
    if (!rbx_g_taskbox_wnd) {
        MessageBoxW(NULL, L"Failed to create taskbox window.", L"RubraBox", MB_ICONERROR);
        exit_code = 1;
        goto cleanup_finish;
    }

    update_monitor_enum();
    rbx_refresh_all_monitor_brightness();
    rbx_config_ensure_template();
    rbx_notes_load();
    rbx_clip_init(); /* capture starts with the app, not with the window */
    rbx_caphook_apply();
    dispatch_pending_command_line();

    /* Both tables are built from the key table, so rebinding quit or About in
     * the settings window takes effect without a restart. Which functions a
     * document window keeps is a column there rather than a second list here:
     * quit belongs everywhere, while Ctrl+R and F5 would reset every setting
     * mid sentence and Ctrl+0 and Ctrl+/- would resize the widgets rather than
     * the text. */
    rbx_keys_apply();

    MSG msg_struct;
    BOOL bRet;
    while ((bRet = GetMessageW(&msg_struct, NULL, 0, 0)) != 0) {
        if (bRet == -1) {
            exit_code = 1;
            break;
        }



        /* TranslateAccelerator matches on the message, not on the window it was
         * for, so one table translated in the message loop applies to every
         * keystroke in the process - including the ones typed into a note. That
         * is how Ctrl+X came to mean quit while editing text, and it was never
         * only Ctrl+X: Ctrl+R and F5 reset every setting, Ctrl+0 and Ctrl+/-
         * resized the widget font, and Alt+F4 closed the program instead of the
         * note. Which table applies is therefore decided by the window the
         * keystroke was headed for. */
        HWND key_target = GetAncestor(msg_struct.hwnd, GA_ROOT);
        HACCEL table = rbx_keys_accel_table(rbx_is_document_window(key_target));

        /* Nothing is translated while the settings window is listening for a
         * chord. The table is what runs a key before its window sees it, which
         * is exactly what must not happen to a key being recorded: F1 would
         * open About, Ctrl+Q would quit the program, and neither would ever
         * reach the row waiting for it. */
        if (rbx_settings_capturing())
            table = NULL;

        BOOL accel_handled = FALSE;
        if (table && rbx_g_taskbox_wnd && TranslateAcceleratorW(rbx_g_taskbox_wnd, table, &msg_struct)) {
            accel_handled = TRUE;
        }
        if (!accel_handled && table && rbx_g_floater_wnd &&
            TranslateAcceleratorW(rbx_g_floater_wnd, table, &msg_struct)) {
            accel_handled = TRUE;
        }

        if (!accel_handled) {
            TranslateMessage(&msg_struct);
            DispatchMessageW(&msg_struct);
        }
    }

    save_alpha_config();

cleanup_finish:
    rbx_config_flush_pending(); /* debounced settings must survive the exit */
    rbx_caphook_shutdown();
    rbx_hilite_shutdown();
    rbx_tabs_shutdown();
    rbx_clip_shutdown();
    rbx_notes_shutdown();       /* an edit made a second ago must not be the one lost */
    rbx_backlight_shutdown();   /* the cached WMI connection, before COM goes away */
    restore_system_gamma();
    rbx_keys_shutdown();

    unregister_global_hotkey(rbx_g_floater_wnd);

    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        DestroyWindow(rbx_g_taskbox_wnd);
        rbx_g_taskbox_wnd = NULL;
    }

    if (rbx_g_about_wnd && IsWindow(rbx_g_about_wnd)) {
        DestroyWindow(rbx_g_about_wnd);
        rbx_g_about_wnd = NULL;
    }
    if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
        DestroyWindow(rbx_g_floater_wnd);
        rbx_g_floater_wnd = NULL;
    }
    if (rbx_g_tooltip_wnd && IsWindow(rbx_g_tooltip_wnd)) {
        DestroyWindow(rbx_g_tooltip_wnd);
        rbx_g_tooltip_wnd = NULL;
    }
    if (rbx_g_commandbox_wnd && IsWindow(rbx_g_commandbox_wnd)) {
        DestroyWindow(rbx_g_commandbox_wnd);
        rbx_g_commandbox_wnd = NULL;
    }

    unregister_app_window_classes(instance);

    if (mutex) {
        CloseHandle(mutex);
        mutex = NULL;
    }

    /* Consolidated cleanup for all global GDI resources */
    release_font_handle(&rbx_g_main_font, TRUE);
    release_font_handle(&rbx_g_floater_time_font, FALSE);
    release_font_handle(&rbx_g_floater_date_font, FALSE);
    release_font_handle(&rbx_g_toolbar_btn_font, FALSE);
    rbx_glyph_release();
    release_brush_handle(&rbx_g_main_bg_brush);
    rbx_flush_solid_brush_cache();
    rbx_flush_pen_cache();
    release_font_handle(&rbx_g_commandbox_font, FALSE);

    /* Clean up all shortcut and window item icons safely */
    for (int i = 0; i < rbx_g_shortcut_count; i++) {
        release_shortcut_item_icon(&rbx_g_shortcuts[i]);
    }
    for (int i = 0; i < rbx_g_window_count; i++) {
        release_window_item_icon(&rbx_g_window_items[i]);
    }

    if (icon_large)
        DestroyIcon(icon_large);
    if (icon_small)
        DestroyIcon(icon_small);
    rbx_reset_audio_endpoint_cache();
    if (com_initialized)
        CoUninitialize();
    return exit_code;
}
