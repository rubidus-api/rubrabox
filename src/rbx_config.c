#include "rbx_config.h"
#include "rbx_keys.h"
#include "rbx_clock.h"
#include "rbx_utils.h"

/* Deferred INI writes.
 *
 * WritePrivateProfileStringW rewrites the whole file on every call, and the
 * wheel and key-repeat paths (alpha, font size, Alt+arrow moves) fire dozens of
 * times a second. Those settings are therefore marked pending and written once
 * the user stops, RBX_CONFIG_FLUSH_DELAY_MS later, or at shutdown. Everything
 * pending re-reads the live globals at flush time, so only the final value ever
 * reaches the disk. */
#define RBX_CONFIG_FLUSH_DELAY_MS 1000

enum {
    RBX_CFG_ALPHA = 1u << 0,
    RBX_CFG_COMMANDBOX_ALPHA = 1u << 1,
    RBX_CFG_FLOATER_FONT = 1u << 2,
    RBX_CFG_TASKBOX_FONT = 1u << 3,
    RBX_CFG_COMMANDBOX_FONT = 1u << 4,
    RBX_CFG_FLOATER_GEOMETRY = 1u << 5,
    RBX_CFG_TASKBOX_GEOMETRY = 1u << 6,
    RBX_CFG_COMMANDBOX_GEOMETRY = 1u << 7
};

typedef struct RbxPendingGeometry {
    int x, y, w, h;
} RbxPendingGeometry;

static unsigned s_pending_mask;
static RbxPendingGeometry s_pending_floater_geometry;
static RbxPendingGeometry s_pending_taskbox_geometry;
static RbxPendingGeometry s_pending_commandbox_geometry;
static UINT_PTR s_flush_timer;

static void write_alpha_config(void);
static void write_commandbox_alpha_config(void);
static void write_floater_font_config(void);
static void write_taskbox_font_config(void);
static void write_commandbox_font_config(void);

static VOID CALLBACK config_flush_timer_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD tick)
{
    (void)hwnd;
    (void)msg;
    (void)id;
    (void)tick;
    rbx_config_flush_pending();
}

static void config_defer(unsigned bits)
{
    s_pending_mask |= bits;

    /* Restart the window on every change, so a burst writes exactly once. */
    if (s_flush_timer)
        KillTimer(NULL, s_flush_timer);
    s_flush_timer = SetTimer(NULL, 0, RBX_CONFIG_FLUSH_DELAY_MS, config_flush_timer_proc);
    if (!s_flush_timer)
        rbx_config_flush_pending(); /* no timer, no deferral: write it now */
}

/* WritePrivateProfileStringW cannot write a comment, and a settings file whose
 * keys are undocumented is one nobody edits by hand. So the keys that have no
 * control anywhere in the interface get their block appended once, with the
 * explanation attached; the profile API leaves comment lines alone afterwards,
 * so this survives every later write. */
void rbx_config_ensure_template(void)
{
    /* Asked as a string: the integer form returns UINT, so "absent" and "0"
     * cannot be told apart. */
    WCHAR probe[16];
    GetPrivateProfileStringW(L"commandbox", L"history_max", L"", probe, (DWORD)RBX_ARRAYSIZE(probe),
                             rbx_g_config_path);
    if (probe[0] != L'\0')
        return;

    /* The keys go in through the profile API, which puts each one inside the
     * section it belongs to. Appending "[commandbox]" as text would create a
     * second section of that name, and the API reads the first one and ignores
     * the rest - the key would be there and would never be read. */
    WritePrivateProfileStringW(L"commandbox", L"history_max", L"64", rbx_g_config_path);
    if (GetPrivateProfileIntW(L"clipboard", L"max", 0, rbx_g_config_path) == 0)
        WritePrivateProfileStringW(L"clipboard", L"max", L"16", rbx_g_config_path);

    /* The explanation is appended as comments. It goes at the end rather than
     * beside each key, because inserting a line into a file the profile API
     * rewrites is not something that API offers - but comment lines anywhere in
     * the file survive every later write, which is what makes this worth
     * doing at all. */
    static const WCHAR block[] =
        L"\r\n"
        L"; ---------------------------------------------------------------------\r\n"
        L"; Two keys have no control anywhere in the interface:\r\n"
        L";\r\n"
        L";   [commandbox] history_max   how many command lines Shift+Left and\r\n"
        L";                              Shift+Right walk back through. 1-256.\r\n"
        L";                              Lowering it drops the oldest at once.\r\n"
        L";                              The lines are never written to disk.\r\n"
        L";\r\n"
        L";   [clipboard]  max           how many clipboard entries to keep, 1-64.\r\n"
        L";                              Also set from the L window, or with\r\n"
        L";                              'write value clip-max <n>'.\r\n"
        L";                              The clips are never written to disk.\r\n"
        L";\r\n"
        L";   [taskbox]    show_tabs     1 gives a tabbed application's tabs their own\r\n"
        L";                              task icons. Also in the O menu as\r\n"
        L";                              'Show Tabs as Task Icons'. Default 0: reading\r\n"
        L";                              tabs means asking the other application, which\r\n"
        L";                              is slow, so it is asked only every few seconds\r\n"
        L";                              and only of the classes listed below.\r\n"
        L";\r\n"
        L";   [taskbox]    tab_classes   extra window classes to look for tabs in,\r\n"
        L";                              separated by semicolons. Chromium browsers,\r\n"
        L";                              Explorer, Firefox, Windows Terminal and Notepad\r\n"
        L";                              are built in; this is for anything else.\r\n"
        L";                              'show windows class' in the command box prints\r\n"
        L";                              the class of every open window.\r\n"
        L";                              e.g. tab_classes=SomeApp_Frame;OtherApp\r\n"
        L";\r\n"
        L"; RubraBox rewrites this file as settings change. Comments survive that;\r\n"
        L"; a value you edit by hand while it is running may not.\r\n";

    WCHAR normalized[RBX_MAX_PATH];
    normalize_path_for_api(rbx_g_config_path, normalized, RBX_MAX_PATH);
    HANDLE file = CreateFileW(normalized, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return;

    /* Match the encoding the file already has: the profile API writes UTF-16
     * only into a file that starts with a byte-order mark, and mixing the two
     * would corrupt whichever half was written the other way. */
    BOOL wide = FALSE;
    HANDLE probe_file = CreateFileW(normalized, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (probe_file != INVALID_HANDLE_VALUE) {
        unsigned char bom[2] = {0, 0};
        DWORD got = 0;
        if (ReadFile(probe_file, bom, sizeof(bom), &got, NULL) && got == 2)
            wide = (bom[0] == 0xFF && bom[1] == 0xFE);
        CloseHandle(probe_file);
    }

    DWORD written = 0;
    if (wide) {
        WriteFile(file, block, (DWORD)(sizeof(block) - sizeof(WCHAR)), &written, NULL);
    } else {
        int need = WideCharToMultiByte(CP_ACP, 0, block, -1, NULL, 0, NULL, NULL);
        if (need > 1) {
            char *narrow = (char *)malloc((size_t)need);
            if (narrow) {
                WideCharToMultiByte(CP_ACP, 0, block, -1, narrow, need, NULL, NULL);
                WriteFile(file, narrow, (DWORD)(need - 1), &written, NULL);
                free(narrow);
            }
        }
    }
    CloseHandle(file);
}

void rbx_config_flush_pending(void)
{
    if (s_flush_timer) {
        KillTimer(NULL, s_flush_timer);
        s_flush_timer = 0;
    }

    unsigned mask = s_pending_mask;
    s_pending_mask = 0;
    if (!mask)
        return;

    if (mask & RBX_CFG_ALPHA)
        write_alpha_config();
    if (mask & RBX_CFG_COMMANDBOX_ALPHA)
        write_commandbox_alpha_config();
    if (mask & RBX_CFG_FLOATER_FONT)
        write_floater_font_config();
    if (mask & RBX_CFG_TASKBOX_FONT)
        write_taskbox_font_config();
    if (mask & RBX_CFG_COMMANDBOX_FONT)
        write_commandbox_font_config();
    if (mask & RBX_CFG_FLOATER_GEOMETRY)
        save_config(L"floater", s_pending_floater_geometry.x, s_pending_floater_geometry.y,
                    s_pending_floater_geometry.w, s_pending_floater_geometry.h);
    if (mask & RBX_CFG_TASKBOX_GEOMETRY)
        save_config(L"taskbox", s_pending_taskbox_geometry.x, s_pending_taskbox_geometry.y,
                    s_pending_taskbox_geometry.w, s_pending_taskbox_geometry.h);
    if (mask & RBX_CFG_COMMANDBOX_GEOMETRY)
        save_config(L"commandbox", s_pending_commandbox_geometry.x, s_pending_commandbox_geometry.y,
                    s_pending_commandbox_geometry.w, s_pending_commandbox_geometry.h);
}

void load_config(const WCHAR *section, int *x, int *y, int *w, int *h, int def_x, int def_y, int def_w, int def_h)
{
    WCHAR buf[32] = {0};
    WCHAR def_buf[32] = {0};
    WCHAR *endptr;
    rbx_wsprintf(def_buf, 32, L"%d", def_x);
    GetPrivateProfileStringW(section, L"x", def_buf, buf, 32, rbx_g_config_path);
    *x = (int)wcstol(buf, &endptr, 10);
    if (endptr == buf)
        *x = def_x;

    rbx_wsprintf(def_buf, 32, L"%d", def_y);
    GetPrivateProfileStringW(section, L"y", def_buf, buf, 32, rbx_g_config_path);
    *y = (int)wcstol(buf, &endptr, 10);
    if (endptr == buf)
        *y = def_y;

    UINT uw = GetPrivateProfileIntW(section, L"w", def_w, rbx_g_config_path);
    *w = (uw == 0 || uw > 30000) ? def_w : (int)uw;

    UINT uh = GetPrivateProfileIntW(section, L"h", def_h, rbx_g_config_path);
    *h = (uh == 0 || uh > 30000) ? def_h : (int)uh;

    save_config(section, *x, *y, *w, *h);
}

void save_config(const WCHAR *section, int x, int y, int w, int h)
{
    WCHAR buf[32];
    rbx_wsprintf(buf, 32, L"%d", x);
    WritePrivateProfileStringW(section, L"x", buf, rbx_g_config_path);
    rbx_wsprintf(buf, 32, L"%d", y);
    WritePrivateProfileStringW(section, L"y", buf, rbx_g_config_path);
    rbx_wsprintf(buf, 32, L"%d", w);
    WritePrivateProfileStringW(section, L"w", buf, rbx_g_config_path);
    rbx_wsprintf(buf, 32, L"%d", h);
    WritePrivateProfileStringW(section, L"h", buf, rbx_g_config_path);
}

void save_window_geometry_config(const WCHAR *section, int x, int y, int w, int h)
{
    if (!section)
        return;
    save_config(section, x, y, w, h);
}

void save_floater_geometry_config(int x, int y, int w, int h)
{
    RbxPendingGeometry g = {x, y, w, h};
    s_pending_floater_geometry = g;
    config_defer(RBX_CFG_FLOATER_GEOMETRY);
}

void save_taskbox_geometry_config(int x, int y, int w, int h)
{
    RbxPendingGeometry g = {x, y, w, h};
    s_pending_taskbox_geometry = g;
    config_defer(RBX_CFG_TASKBOX_GEOMETRY);
}

void save_commandbox_geometry_config(int x, int y, int w, int h)
{
    RbxPendingGeometry g = {x, y, w, h};
    s_pending_commandbox_geometry = g;
    config_defer(RBX_CFG_COMMANDBOX_GEOMETRY);
}

/* [colors]: every accent color as RRGGBB hex, self-healing like the other
 * settings (defaults are written back so the keys are discoverable). */
static void save_color_value(const WCHAR *key, COLORREF color)
{
    WCHAR buf[8];
    rbx_wsprintf(buf, RBX_ARRAYSIZE(buf), L"%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    WritePrivateProfileStringW(L"colors", key, buf, rbx_g_config_path);
}

void rbx_config_save_color(const WCHAR *key, COLORREF color)
{
    save_color_value(key, color);
}

/* The defaults before the inanis palette (2026-11-12). Every value is written
 * back when it is read, so each config.ini holds the old defaults verbatim;
 * one that still does was never chosen, and takes the new default. A colour
 * changed by hand is kept. */
static const struct {
    const WCHAR *key;
    COLORREF old;
} s_color_old_defaults[] = {
    {L"scheme_bg", RGB(20, 20, 20)},       {L"scheme_border", RGB(160, 160, 160)},
    {L"scheme_text", RGB(255, 255, 255)},  {L"scheme_flash", RGB(180, 130, 240)},
    {L"scheme_selected", RGB(80, 80, 80)}, {L"focus_bg", RGB(255, 210, 40)},
};

static COLORREF color_upgrade_default(const WCHAR *key, COLORREF color, COLORREF def)
{
    for (size_t i = 0; i < RBX_ARRAYSIZE(s_color_old_defaults); ++i) {
        if (lstrcmpW(key, s_color_old_defaults[i].key) == 0 && color == s_color_old_defaults[i].old)
            return def;
    }
    return color;
}

static COLORREF load_color_value(const WCHAR *key, COLORREF def)
{
    WCHAR buf[16] = {0};
    WCHAR def_buf[8];
    rbx_wsprintf(def_buf, RBX_ARRAYSIZE(def_buf), L"%02X%02X%02X", GetRValue(def), GetGValue(def), GetBValue(def));
    GetPrivateProfileStringW(L"colors", key, def_buf, buf, RBX_ARRAYSIZE(buf), rbx_g_config_path);

    COLORREF color = def;
    if (lstrlenW(buf) == 6) {
        WCHAR *endptr = NULL;
        unsigned long value = wcstoul(buf, &endptr, 16);
        if (endptr && *endptr == L'\0') {
            color = RGB((value >> 16) & 0xFFu, (value >> 8) & 0xFFu, value & 0xFFu);
        }
    }
    color = color_upgrade_default(key, color, def);
    save_color_value(key, color);
    return color;
}

static BOOL CALLBACK scheme_notify_window_proc(HWND hwnd, LPARAM l_param)
{
    (void)l_param;
    if (rbx_is_document_window(hwnd)) {
        SendMessageW(hwnd, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        return TRUE;
    }
    WCHAR cls[64];
    if (GetClassNameW(hwnd, cls, (int)RBX_ARRAYSIZE(cls)) > 0) {
        if (lstrcmpiW(cls, RBX_CLASS_TABBOX) == 0 || lstrcmpiW(cls, RBX_CLASS_AVBOX) == 0 ||
            lstrcmpiW(cls, RBX_CLASS_MONITOR) == 0) {
            apply_dwm_attributes(hwnd);
            RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
    }
    return TRUE;
}

void rbx_config_set_scheme(int scheme)
{
    rbx_g_color_scheme_kind = (scheme == RBX_SCHEME_PLAIN) ? RBX_SCHEME_PLAIN : RBX_SCHEME_INANIS;
    WritePrivateProfileStringW(L"colors", L"scheme",
                               (rbx_g_color_scheme_kind == RBX_SCHEME_PLAIN) ? L"plain" : L"inanis", rbx_g_config_path);
    refresh_theme_surfaces(rbx_g_taskbox_wnd);
    EnumThreadWindows(GetCurrentThreadId(), scheme_notify_window_proc, 0);
}

void load_colors_config(void)
{
    WCHAR scheme_buf[16] = {0};
    GetPrivateProfileStringW(L"colors", L"scheme", L"inanis", scheme_buf, (DWORD)RBX_ARRAYSIZE(scheme_buf),
                             rbx_g_config_path);
    rbx_g_color_scheme_kind = (lstrcmpiW(scheme_buf, L"plain") == 0) ? RBX_SCHEME_PLAIN : RBX_SCHEME_INANIS;
    WritePrivateProfileStringW(L"colors", L"scheme",
                               (rbx_g_color_scheme_kind == RBX_SCHEME_PLAIN) ? L"plain" : L"inanis", rbx_g_config_path);

    rbx_g_custom_palette.bg = load_color_value(L"scheme_bg", RBX_THEME_CUSTOM_BG);
    rbx_g_custom_palette.border = load_color_value(L"scheme_border", RBX_THEME_CUSTOM_BORDER);
    rbx_g_custom_palette.text = load_color_value(L"scheme_text", RBX_THEME_CUSTOM_TEXT);
    rbx_g_custom_palette.flash = load_color_value(L"scheme_flash", RBX_THEME_CUSTOM_FLASH);
    rbx_g_custom_palette.selected = load_color_value(L"scheme_selected", RBX_THEME_CUSTOM_SELECTED);
    rbx_g_color_focus_bg = load_color_value(L"focus_bg", RBX_COLOR_FOCUS_BG_DEFAULT);
    rbx_g_color_stat_cpu = load_color_value(L"stat_cpu", RBX_COLOR_STAT_CPU_DEFAULT);
    rbx_g_color_stat_mem = load_color_value(L"stat_mem", RBX_COLOR_STAT_MEM_DEFAULT);
    rbx_g_color_stat_bat = load_color_value(L"stat_bat", RBX_COLOR_STAT_BAT_DEFAULT);
    rbx_g_color_stat_temp = load_color_value(L"stat_temp", RBX_COLOR_STAT_TEMP_DEFAULT);
    rbx_g_color_stat_gpu = load_color_value(L"stat_gpu", RBX_COLOR_STAT_GPU_DEFAULT);
    rbx_g_color_clock_blink = load_color_value(L"clock_blink", RBX_COLOR_CLOCK_BLINK_DEFAULT);
    rbx_g_color_value_alpha_lo = load_color_value(L"value_alpha_low", RBX_COLOR_VALUE_ALPHA_LO_DEFAULT);
    rbx_g_color_value_alpha_hi = load_color_value(L"value_alpha_high", RBX_COLOR_VALUE_ALPHA_HI_DEFAULT);
    rbx_g_color_value_bright_lo = load_color_value(L"value_brightness_low", RBX_COLOR_VALUE_BRIGHT_LO_DEFAULT);
    rbx_g_color_value_bright_hi = load_color_value(L"value_brightness_high", RBX_COLOR_VALUE_BRIGHT_HI_DEFAULT);
    rbx_g_color_value_vol_lo = load_color_value(L"value_volume_low", RBX_COLOR_VALUE_VOL_LO_DEFAULT);
    rbx_g_color_value_vol_hi = load_color_value(L"value_volume_high", RBX_COLOR_VALUE_VOL_HI_DEFAULT);
}

void reset_colors_config(void)
{
    rbx_g_color_scheme_kind = RBX_SCHEME_INANIS;
    WritePrivateProfileStringW(L"colors", L"scheme", L"inanis", rbx_g_config_path);
    color_scheme_t defaults = {RBX_THEME_CUSTOM_BG, RBX_THEME_CUSTOM_BORDER, RBX_THEME_CUSTOM_TEXT, RBX_THEME_CUSTOM_FLASH,
                               RBX_THEME_CUSTOM_SELECTED};
    rbx_g_custom_palette = defaults;
    rbx_g_color_focus_bg = RBX_COLOR_FOCUS_BG_DEFAULT;
    rbx_g_color_stat_cpu = RBX_COLOR_STAT_CPU_DEFAULT;
    rbx_g_color_stat_mem = RBX_COLOR_STAT_MEM_DEFAULT;
    rbx_g_color_stat_bat = RBX_COLOR_STAT_BAT_DEFAULT;
    rbx_g_color_stat_temp = RBX_COLOR_STAT_TEMP_DEFAULT;
    rbx_g_color_stat_gpu = RBX_COLOR_STAT_GPU_DEFAULT;
    rbx_g_color_clock_blink = RBX_COLOR_CLOCK_BLINK_DEFAULT;
    rbx_g_color_value_alpha_lo = RBX_COLOR_VALUE_ALPHA_LO_DEFAULT;
    rbx_g_color_value_alpha_hi = RBX_COLOR_VALUE_ALPHA_HI_DEFAULT;
    rbx_g_color_value_bright_lo = RBX_COLOR_VALUE_BRIGHT_LO_DEFAULT;
    rbx_g_color_value_bright_hi = RBX_COLOR_VALUE_BRIGHT_HI_DEFAULT;
    rbx_g_color_value_vol_lo = RBX_COLOR_VALUE_VOL_LO_DEFAULT;
    rbx_g_color_value_vol_hi = RBX_COLOR_VALUE_VOL_HI_DEFAULT;

    save_color_value(L"scheme_bg", rbx_g_custom_palette.bg);
    save_color_value(L"scheme_border", rbx_g_custom_palette.border);
    save_color_value(L"scheme_text", rbx_g_custom_palette.text);
    save_color_value(L"scheme_flash", rbx_g_custom_palette.flash);
    save_color_value(L"scheme_selected", rbx_g_custom_palette.selected);
    save_color_value(L"focus_bg", rbx_g_color_focus_bg);
    save_color_value(L"stat_cpu", rbx_g_color_stat_cpu);
    save_color_value(L"stat_mem", rbx_g_color_stat_mem);
    save_color_value(L"stat_bat", rbx_g_color_stat_bat);
    save_color_value(L"stat_temp", rbx_g_color_stat_temp);
    save_color_value(L"stat_gpu", rbx_g_color_stat_gpu);
    save_color_value(L"clock_blink", rbx_g_color_clock_blink);
    save_color_value(L"value_alpha_low", rbx_g_color_value_alpha_lo);
    save_color_value(L"value_alpha_high", rbx_g_color_value_alpha_hi);
    save_color_value(L"value_brightness_low", rbx_g_color_value_bright_lo);
    save_color_value(L"value_brightness_high", rbx_g_color_value_bright_hi);
    save_color_value(L"value_volume_low", rbx_g_color_value_vol_lo);
    save_color_value(L"value_volume_high", rbx_g_color_value_vol_hi);

    update_theme_colors();
}

void load_floater_stats_config(void)
{
    int value = (int)GetPrivateProfileIntW(L"floater", L"show_stats", 1, rbx_g_config_path);
    rbx_g_floater_show_stats = (value != 0);
    WritePrivateProfileStringW(L"floater", L"show_stats", rbx_g_floater_show_stats ? L"1" : L"0", rbx_g_config_path);
}

void load_floater_font_config()
{
    UINT fs = GetPrivateProfileIntW(L"floater", L"font_size", 28, rbx_g_config_path);
    if (fs < RBX_FLOATER_MIN_FONT_SIZE)
        fs = RBX_FLOATER_MIN_FONT_SIZE;
    if (fs > RBX_FLOATER_MAX_FONT_SIZE)
        fs = RBX_FLOATER_MAX_FONT_SIZE;
    rbx_g_floater_font_size = (int)fs;

    save_floater_font_config();
}

void save_floater_font_config()
{
    config_defer(RBX_CFG_FLOATER_FONT);
}

static void write_floater_font_config(void)
{
    WCHAR buf[32];
    if (rbx_g_floater_font_size < RBX_FLOATER_MIN_FONT_SIZE)
        rbx_g_floater_font_size = RBX_FLOATER_MIN_FONT_SIZE;
    if (rbx_g_floater_font_size > RBX_FLOATER_MAX_FONT_SIZE)
        rbx_g_floater_font_size = RBX_FLOATER_MAX_FONT_SIZE;
    rbx_wsprintf(buf, 32, L"%d", rbx_g_floater_font_size);
    WritePrivateProfileStringW(L"floater", L"font_size", buf, rbx_g_config_path);
}

void load_taskbox_font_config()
{
    UINT fs = GetPrivateProfileIntW(L"taskbox", L"font_size", 16, rbx_g_config_path);
    if (fs < 12)
        fs = 12;
    if (fs > 128)
        fs = 128;
    rbx_g_edit_font_size = -SC((int)fs);

    UINT is = GetPrivateProfileIntW(L"taskbox", L"icon_size", 22, rbx_g_config_path);
    if (is < 16)
        is = 16;
    if (is > 128)
        is = 128;
    rbx_g_current_font_size = -SC((int)is);

    save_taskbox_font_config();
}

void save_taskbox_font_config()
{
    config_defer(RBX_CFG_TASKBOX_FONT);
}

static void write_taskbox_font_config(void)
{
    WCHAR buf[32];
    int unscaled = (int)(ABS(rbx_g_edit_font_size) / (rbx_g_scale_factor > 0 ? rbx_g_scale_factor : 1.0) + 0.5);
    if (unscaled < 12)
        unscaled = 12;
    if (unscaled > 128)
        unscaled = 128;
    rbx_wsprintf(buf, 32, L"%d", unscaled);
    WritePrivateProfileStringW(L"taskbox", L"font_size", buf, rbx_g_config_path);

    int unscaled_icon = (int)(ABS(rbx_g_current_font_size) / (rbx_g_scale_factor > 0 ? rbx_g_scale_factor : 1.0) + 0.5);
    if (unscaled_icon < 16)
        unscaled_icon = 16;
    if (unscaled_icon > 128)
        unscaled_icon = 128;
    rbx_wsprintf(buf, 32, L"%d", unscaled_icon);
    WritePrivateProfileStringW(L"taskbox", L"icon_size", buf, rbx_g_config_path);
}

void load_commandbox_font_config()
{
    GetPrivateProfileStringW(L"commandbox", L"font_name", L"Consolas", rbx_g_commandbox_font_name, LF_FACESIZE,
                             rbx_g_config_path);
    if (rbx_g_commandbox_font_name[0] == L'\0') {
        StringCchCopyW(rbx_g_commandbox_font_name, LF_FACESIZE, L"Consolas");
    }

    UINT size = GetPrivateProfileIntW(L"commandbox", L"font_size", 16, rbx_g_config_path);
    if (size < 8)
        size = 8;
    if (size > 72)
        size = 72;
    rbx_g_commandbox_font_size = -SC((int)size);

    save_commandbox_font_config();
}

void save_commandbox_font_config()
{
    config_defer(RBX_CFG_COMMANDBOX_FONT);
}

static void write_commandbox_font_config(void)
{
    WCHAR buf[32];
    WritePrivateProfileStringW(L"commandbox", L"font_name", rbx_g_commandbox_font_name, rbx_g_config_path);
    int unscaled = (int)(ABS(rbx_g_commandbox_font_size) / (rbx_g_scale_factor > 0 ? rbx_g_scale_factor : 1.0) + 0.5);
    if (unscaled < 8)
        unscaled = 8;
    if (unscaled > 72)
        unscaled = 72;
    rbx_wsprintf(buf, 32, L"%d", unscaled);
    WritePrivateProfileStringW(L"commandbox", L"font_size", buf, rbx_g_config_path);
}

int get_alpha_config(const WCHAR *section, int def_alpha)
{
    int a = rbx_clamp_alpha((int)GetPrivateProfileIntW(section, L"alpha", def_alpha, rbx_g_config_path));

    WCHAR buf[32];
    rbx_wsprintf(buf, 32, L"%d", a);
    WritePrivateProfileStringW(section, L"alpha", buf, rbx_g_config_path);

    return a;
}

void load_font_name_config()
{
    GetPrivateProfileStringW(L"etc", L"font_name", L"Segoe UI", rbx_g_font_name, 64, rbx_g_config_path);
    if (wcslen(rbx_g_font_name) == 0) {
        wcscpy(rbx_g_font_name, L"Segoe UI");
    }

    /* The documents' family defaults to the interface's, which is what notes
     * and clipboard entries used before they had one of their own - so an
     * existing config keeps looking exactly as it did until someone chooses
     * otherwise. */
    GetPrivateProfileStringW(L"etc", L"doc_font_name", rbx_g_font_name, rbx_g_doc_font_name, 64, rbx_g_config_path);
    if (wcslen(rbx_g_doc_font_name) == 0) {
        wcscpy(rbx_g_doc_font_name, rbx_g_font_name);
    }

    save_font_name_config();
}

void save_font_name_config()
{
    WritePrivateProfileStringW(L"etc", L"font_name", rbx_g_font_name, rbx_g_config_path);
    WritePrivateProfileStringW(L"etc", L"doc_font_name", rbx_g_doc_font_name, rbx_g_config_path);
}

/* Kept as the name every caller already uses; the chords themselves live in
 * rbx_keys.c, which knows how many there are and re-registers all of them. */
BOOL register_global_hotkey(HWND hwnd, BOOL warn_on_failure)
{
    if (!hwnd || !IsWindow(hwnd))
        return FALSE;

    rbx_keys_apply();
    if (!rbx_g_hotkey_registered && warn_on_failure) {
        MessageBoxW(NULL, L"Global hotkey registration failed. Another program may be using the assigned hotkey.",
                    L"RubraBox", MB_ICONWARNING);
    }
    return rbx_g_hotkey_registered;
}

void unregister_global_hotkey(HWND hwnd)
{
    if (rbx_g_hotkey_registered && hwnd && IsWindow(hwnd)) {
        for (int id = 1; id <= RBX_KEY_MAX_BINDINGS; ++id)
            UnregisterHotKey(hwnd, id);
        rbx_g_hotkey_registered = FALSE;
    }
}

void save_alpha_config()
{
    config_defer(RBX_CFG_ALPHA);
}

static void write_alpha_config(void)
{
    WCHAR buf[32];
    rbx_wsprintf(buf, 32, L"%u", (UINT)rbx_g_floater_alpha);
    WritePrivateProfileStringW(L"floater", L"alpha", buf, rbx_g_config_path);
    rbx_wsprintf(buf, 32, L"%u", (UINT)rbx_g_taskbox_alpha);
    WritePrivateProfileStringW(L"taskbox", L"alpha", buf, rbx_g_config_path);
}

void save_commandbox_alpha_config()
{
    config_defer(RBX_CFG_COMMANDBOX_ALPHA);
}

static void write_commandbox_alpha_config(void)
{
    WCHAR buf[32];
    rbx_wsprintf(buf, 32, L"%u", (UINT)rbx_g_commandbox_alpha);
    WritePrivateProfileStringW(L"commandbox", L"alpha", buf, rbx_g_config_path);
}

void rbx_config_reset_all(HWND hwnd)
{
    /* The reset writes every key itself, so pending values must not land after it. */
    if (s_flush_timer) {
        KillTimer(NULL, s_flush_timer);
        s_flush_timer = 0;
    }
    s_pending_mask = 0;

    (void)hwnd;
    reset_colors_config();
    for (int page = RBX_DOC_PAGE_OTHER + 1; page < RBX_DOC_PAGE_COUNT; ++page) {
        rbx_document_set_page_color(page, RBX_DOC_COLOR_TEXT, FALSE, 0); /* back to the theme */
        rbx_document_set_page_color(page, RBX_DOC_COLOR_BG, FALSE, 0);
        rbx_document_set_page_alpha(page, 255); /* the command box is reset below, by its own value */
    }
    rbx_clock_reset_all(); /* formats, hover region and blink; the floater is laid out again below */
    refresh_theme_surfaces(rbx_g_taskbox_wnd);
    rbx_g_floater_alpha = 204;
    rbx_g_taskbox_alpha = 204;
    rbx_g_floater_font_size = 28;
    int target_icon_size = SC(22);
    rbx_g_current_font_size = -target_icon_size;
    rbx_g_edit_font_size = -SC(16);
    wcscpy(rbx_g_font_name, L"Segoe UI");
    rbx_key_reset_all(); /* every binding back to its built-in default */

    save_alpha_config();
    save_floater_font_config();
    save_taskbox_font_config();
    save_font_name_config();
    save_floater_geometry_config(100, 100, SC(80), SC(55));
    save_taskbox_geometry_config(200, 200, SC(RBX_WINDOW_WIDTH), SC(RBX_WINDOW_HEIGHT));

    rbx_g_commandbox_alpha = 204;
    rbx_g_commandbox_font_size = -SC(16);
    wcscpy(rbx_g_commandbox_font_name, L"Consolas");
    save_commandbox_font_config();
    save_commandbox_alpha_config();
    save_commandbox_geometry_config(100, 100, SC(400), SC(300));

    if (rbx_g_commandbox_wnd && IsWindow(rbx_g_commandbox_wnd)) {
        SetLayeredWindowAttributes(rbx_g_commandbox_wnd, 0, rbx_g_commandbox_alpha, LWA_ALPHA);
        SetWindowPos(rbx_g_commandbox_wnd, NULL, 100, 100, SC(400), SC(300), SWP_NOZORDER | SWP_NOACTIVATE);
        load_commandbox_font();
        if (rbx_g_commandbox_out_wnd)
            SendMessageW(rbx_g_commandbox_out_wnd, WM_SETFONT, (WPARAM)rbx_g_commandbox_font, TRUE);
        if (rbx_g_commandbox_in_wnd)
            SendMessageW(rbx_g_commandbox_in_wnd, WM_SETFONT, (WPARAM)rbx_g_commandbox_font, TRUE);
        if (rbx_g_commandbox_btn_wnd)
            SendMessageW(rbx_g_commandbox_btn_wnd, WM_SETFONT, (WPARAM)rbx_g_commandbox_font, TRUE);
        RECT rc_client;
        GetClientRect(rbx_g_commandbox_wnd, &rc_client);
        SendMessageW(rbx_g_commandbox_wnd, WM_SIZE, 0, MAKELPARAM(rc_client.right, rc_client.bottom));
    }

    if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
        SetLayeredWindowAttributes(rbx_g_floater_wnd, 0, rbx_g_floater_alpha, LWA_ALPHA);
        release_font_handle(&rbx_g_floater_time_font, FALSE);
        release_font_handle(&rbx_g_floater_date_font, FALSE);
        SetWindowPos(rbx_g_floater_wnd, NULL, 100, 100, SC(80), SC(55), SWP_NOZORDER | SWP_NOACTIVATE);
        update_floater_layout(rbx_g_floater_wnd);
        InvalidateRect(rbx_g_floater_wnd, NULL, TRUE);
    }

    if (rbx_g_taskbox_wnd && IsWindow(rbx_g_taskbox_wnd)) {
        SetLayeredWindowAttributes(rbx_g_taskbox_wnd, RBX_TRANSPARENT_KEY, rbx_g_taskbox_alpha, LWA_COLORKEY | LWA_ALPHA);

        release_font_handle(&rbx_g_toolbar_btn_font, FALSE);
        release_font_handle(&rbx_g_main_font, TRUE);

        SetWindowPos(rbx_g_taskbox_wnd, NULL, 200, 200, SC(RBX_WINDOW_WIDTH), SC(RBX_WINDOW_HEIGHT),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        update_layout(rbx_g_taskbox_wnd);

        if (rbx_g_edit_msg_wnd) {
            rbx_g_main_font = CreateFontW(rbx_g_edit_font_size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                         DEFAULT_PITCH | FF_SWISS, rbx_g_font_name);
            if (!rbx_g_main_font)
                rbx_g_main_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            SendMessageW(rbx_g_edit_msg_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        }

        if (rbx_g_tooltip_wnd && rbx_g_main_font) {
            SendMessageW(rbx_g_tooltip_wnd, WM_SETFONT, (WPARAM)rbx_g_main_font, TRUE);
        }

        RECT rc = {0};
        GetWindowRect(rbx_g_taskbox_wnd, &rc);
        int border = rbx_box_band();
        int tb_width = (rc.right - rc.left) - border * 2;
        if (tb_width <= 0)
            tb_width = 1;
        int cols = get_items_per_row(tb_width, target_icon_size);
        if (cols <= 0)
            cols = 1;
        int exact_tb_width = rbx_snap_width_for_cols(cols, target_icon_size);
        int new_w = exact_tb_width + border * 2;

        if ((rc.right - rc.left) != new_w) {
            SetWindowPos(rbx_g_taskbox_wnd, NULL, 0, 0, new_w, rc.bottom - rc.top,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            GetWindowRect(rbx_g_taskbox_wnd, &rc);
            save_taskbox_geometry_config(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        }

        rbx_taskbox_invalidate(TRUE);
    }

    update_monitor_enum();
    int mx = SC(300), my = SC(300);
    for (int i = 0; i < rbx_g_monitor_count; i++) {
        if (rbx_g_monitors[i].active && rbx_g_monitors[i].hwnd) {
            int m_w = SC(640);
            int mmw = rbx_g_monitors[i].rcMonitor.right - rbx_g_monitors[i].rcMonitor.left;
            int mmh = rbx_g_monitors[i].rcMonitor.bottom - rbx_g_monitors[i].rcMonitor.top;
            int m_h = (mmw > 0) ? (m_w * mmh / mmw) : SC(480);
            /* That is the preview; the caption and borders go round it. */
            RECT frame = {0, 0, m_w, m_h};
            if (AdjustWindowRectEx(&frame, (DWORD)GetWindowLongPtrW(rbx_g_monitors[i].hwnd, GWL_STYLE), FALSE,
                                   (DWORD)GetWindowLongPtrW(rbx_g_monitors[i].hwnd, GWL_EXSTYLE))) {
                m_w = frame.right - frame.left;
                m_h = frame.bottom - frame.top;
            }
            if (IsZoomed(rbx_g_monitors[i].hwnd) || IsIconic(rbx_g_monitors[i].hwnd))
                ShowWindow(rbx_g_monitors[i].hwnd, SW_RESTORE);

            SetWindowPos(rbx_g_monitors[i].hwnd, NULL, mx, my, m_w, m_h, SWP_NOZORDER | SWP_NOACTIVATE);

            WCHAR key_x[64], key_y[64], key_w[64], key_h[64], key_name[64];
            StringCchPrintfW(key_x, 64, L"monitor%d_x", i + 1);
            StringCchPrintfW(key_y, 64, L"monitor%d_y", i + 1);
            StringCchPrintfW(key_w, 64, L"monitor%d_w", i + 1);
            StringCchPrintfW(key_h, 64, L"monitor%d_h", i + 1);
            StringCchPrintfW(key_name, 64, L"monitor%d_name", i + 1);
            WritePrivateProfileStringW(L"monitor", key_name, rbx_g_monitors[i].name, rbx_g_config_path);

            WCHAR buf[32];
            rbx_wsprintf(buf, 32, L"%d", mx);
            WritePrivateProfileStringW(L"monitor", key_x, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", my);
            WritePrivateProfileStringW(L"monitor", key_y, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", m_w);
            WritePrivateProfileStringW(L"monitor", key_w, buf, rbx_g_config_path);
            rbx_wsprintf(buf, 32, L"%d", m_h);
            WritePrivateProfileStringW(L"monitor", key_h, buf, rbx_g_config_path);

            mx += SC(50);
            my += SC(50);
        }
    }
}
