/* The on/off settings, in one list.
 *
 * Each row knows how to read itself, how to apply itself, and where it is
 * written. The Options submenu, `show option`, `write option` and the settings
 * window are all loops over this table rather than a branch per setting. */
#include "rbx_options.h"
#include "rbx_globals.h"
#include "rbx_utils.h"
#include "rbx_tabs.h"
#include "rbx_caphook.h"
#include "widgets/rbx_floater.h"
#include "widgets/rbx_taskbox.h"
#include "widgets/rbx_hilite.h"
#include "widgets/rbx_tabbox.h"

/* The ini key stays [floater] show_stats: the label and the command-line name
 * are what a reader sees, and renaming the file key would only lose the setting
 * of anyone who already had it. */
enum {
    RBX_OPTION_HOVER_OPEN = 1,
    RBX_OPTION_WINDOW_OUTLINE,
    RBX_OPTION_TAB_BOX,
    RBX_OPTION_TABS,
    RBX_OPTION_CAPTION_MENU,
    RBX_OPTION_STARTUP,
    RBX_OPTION_STAT_BARS,
    RBX_OPTION_GROUP_ROWS
};

#if RBX_TEMP_DISABLE_FLAGGED_FEATURES
#define RBX_OPTION_FLAGGED_AVAILABLE FALSE
#define RBX_OPTION_FLAGGED_NOTE L"off in this build"
#else
#define RBX_OPTION_FLAGGED_AVAILABLE TRUE
#define RBX_OPTION_FLAGGED_NOTE NULL
#endif

static const RbxOptionInfo rbx_options[] = {
    {L"hoveropen", L"Open the Taskbox on Hover",
     L"the pointer resting on the clock opens the taskbox - on its minutes, its hours or both, as set", TRUE, NULL},
    {L"windowoutline", L"Outline the Window Under the Pointer",
     L"pointing at a task icon draws a frame around the window it stands for", TRUE, NULL},
    {L"tabbox", L"Show a Window's Tabs on Hover",
     L"pointing at a tabbed window's icon opens the list of its tabs beside it", TRUE, NULL},
    {L"tabs", L"Show Tabs as Task Icons", L"a tabbed window's tabs each get their own icon", TRUE, NULL},
    {L"captionmenu", L"Menu on Maximize Button", L"right-click any window's maximize button for a menu",
     RBX_OPTION_FLAGGED_AVAILABLE, RBX_OPTION_FLAGGED_NOTE},
    {L"startup", L"Start with Windows", L"one value under the per-user Run key", RBX_OPTION_FLAGGED_AVAILABLE,
     RBX_OPTION_FLAGGED_NOTE},
    {L"statbars", L"Stat Bars on the Floater", L"battery, CPU, memory and temperature, behind the clock",
     TRUE, NULL},
    {L"grouprows", L"Windows, Shortcuts, Buttons by Row",
     L"the taskbox starts a new row for the shortcuts and another for the buttons", TRUE, NULL},
};

int rbx_option_count(void)
{
    return (int)RBX_ARRAYSIZE(rbx_options);
}

BOOL rbx_option_info(int number, RbxOptionInfo *out)
{
    if (!out || number < 1 || number > rbx_option_count())
        return FALSE;
    *out = rbx_options[number - 1];
    return TRUE;
}

BOOL rbx_option_get(int number)
{
    switch (number) {
    case RBX_OPTION_HOVER_OPEN:
        return rbx_g_taskbox_open_on_hover;
    case RBX_OPTION_WINDOW_OUTLINE:
        return rbx_g_window_outline;
    case RBX_OPTION_TAB_BOX:
        return rbx_g_tabbox_on_hover;
    case RBX_OPTION_TABS:
        return rbx_tabs_enabled();
    case RBX_OPTION_CAPTION_MENU:
        return rbx_caphook_enabled();
    case RBX_OPTION_STARTUP:
        return rbx_startup_is_enabled();
    case RBX_OPTION_STAT_BARS:
        return rbx_g_floater_show_stats;
    case RBX_OPTION_GROUP_ROWS:
        return rbx_g_taskbox_group_rows;
    default:
        return FALSE;
    }
}

BOOL rbx_option_set(int number, BOOL value, const WCHAR **out_message)
{
    RbxOptionInfo info;
    if (!rbx_option_info(number, &info))
        return FALSE;

    value = value ? TRUE : FALSE;

    if (!info.available) {
        if (out_message)
            *out_message = L"That option is off in this build.";
        return FALSE;
    }

    switch (number) {
    case RBX_OPTION_HOVER_OPEN:
        rbx_g_taskbox_open_on_hover = value;
        WritePrivateProfileStringW(L"taskbox", L"open_on_hover", value ? L"1" : L"0", rbx_g_config_path);
        if (out_message)
            *out_message = value ? L"Taskbox: opens when the pointer rests on the chosen part of the clock"
                                 : L"Taskbox: opens on a click, not on hover";
        break;
    case RBX_OPTION_WINDOW_OUTLINE:
        rbx_g_window_outline = value;
        WritePrivateProfileStringW(L"taskbox", L"window_outline", value ? L"1" : L"0", rbx_g_config_path);
        if (!value)
            rbx_hilite_hide(); /* one already on screen would otherwise stay */
        if (out_message)
            *out_message = value ? L"Task icons: outline the window they stand for"
                                 : L"Task icons: no outline";
        break;
    case RBX_OPTION_TAB_BOX:
        rbx_g_tabbox_on_hover = value;
        WritePrivateProfileStringW(L"taskbox", L"tab_box", value ? L"1" : L"0", rbx_g_config_path);
        if (!value)
            rbx_tabbox_close();
        if (out_message)
            *out_message = value ? L"Tabs: listed beside the icon on hover" : L"Tabs: no hover list";
        break;
    case RBX_OPTION_TABS:
        rbx_tabs_set_enabled(value);
        /* Forced, so the list is rebuilt from scratch rather than waiting for
         * the tab pass to come round on its own clock. */
        refresh_window_list(TRUE);
        if (out_message)
            *out_message = value ? L"Tabs: shown as their own icons" : L"Tabs: off, one icon per window";
        break;
    case RBX_OPTION_CAPTION_MENU:
        rbx_caphook_set_enabled(value);
        if (out_message)
            *out_message = value ? L"Maximize button: right-click it on any window"
                                 : L"Maximize button: left as Windows has it";
        break;
    case RBX_OPTION_STARTUP:
        if (!rbx_startup_set_enabled(value)) {
            if (out_message)
                *out_message = L"Start with Windows: the registry refused the change";
            return FALSE;
        }
        if (out_message)
            *out_message = value ? L"Start with Windows: on" : L"Start with Windows: off";
        break;
    case RBX_OPTION_STAT_BARS:
        rbx_g_floater_show_stats = value;
        WritePrivateProfileStringW(L"floater", L"show_stats", value ? L"1" : L"0", rbx_g_config_path);
        if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd)) {
            /* The bars are part of the layout, not just paint: dropping them
             * changes how wide the floater wants to be. */
            update_floater_layout(rbx_g_floater_wnd);
            InvalidateRect(rbx_g_floater_wnd, NULL, TRUE);
        }
        if (out_message)
            *out_message = value ? L"Floater: stat bars shown" : L"Floater: stat bars hidden";
        break;
    case RBX_OPTION_GROUP_ROWS:
        rbx_g_taskbox_group_rows = value;
        WritePrivateProfileStringW(L"taskbox", L"rows_by_group", value ? L"1" : L"0", rbx_g_config_path);
        rbx_taskbox_grid_changed();
        if (out_message)
            *out_message = value ? L"Taskbox: windows, shortcuts and buttons each start a row"
                                 : L"Taskbox: windows, shortcuts and buttons share rows";
        break;
    default:
        return FALSE;
    }

    return TRUE;
}

/* A unique leading prefix is enough. Ambiguity returns 0 rather than guessing:
 * picking one of two settings the reader might have meant is worse than making
 * them type another letter. */
int rbx_option_find(const WCHAR *name)
{
    if (!name || !*name)
        return 0;

    size_t len = wcslen(name);
    int match = 0;
    for (int i = 0; i < rbx_option_count(); ++i) {
        if (_wcsnicmp(rbx_options[i].name, name, len) != 0)
            continue;
        if (wcslen(rbx_options[i].name) == len)
            return i + 1; /* exact beats prefix */
        if (match)
            return 0;
        match = i + 1;
    }
    return match;
}

BOOL rbx_option_parse_value(int number, const WCHAR *text, BOOL *out)
{
    if (!text || !*text || !out)
        return FALSE;

    if (_wcsicmp(text, L"on") == 0 || _wcsicmp(text, L"1") == 0 || _wcsicmp(text, L"yes") == 0 ||
        _wcsicmp(text, L"true") == 0) {
        *out = TRUE;
        return TRUE;
    }
    if (_wcsicmp(text, L"off") == 0 || _wcsicmp(text, L"0") == 0 || _wcsicmp(text, L"no") == 0 ||
        _wcsicmp(text, L"false") == 0) {
        *out = FALSE;
        return TRUE;
    }
    if (_wcsicmp(text, L"toggle") == 0 || _wcsicmp(text, L"t") == 0) {
        *out = rbx_option_get(number) ? FALSE : TRUE;
        return TRUE;
    }
    return FALSE;
}

void rbx_options_load(void)
{
    rbx_g_taskbox_open_on_hover =
        (GetPrivateProfileIntW(L"taskbox", L"open_on_hover", 0, rbx_g_config_path) != 0);
    rbx_g_window_outline = (GetPrivateProfileIntW(L"taskbox", L"window_outline", 1, rbx_g_config_path) != 0);
    rbx_g_tabbox_on_hover = (GetPrivateProfileIntW(L"taskbox", L"tab_box", 1, rbx_g_config_path) != 0);
    /* Off unless the file says otherwise, and written back so the key is there
     * to be found. Until 2026-11-08 this was [taskbox] group_rows, on by
     * default and written back on every start - so every file has group_rows=1
     * in it, and reading that would keep the rows the owner asked to be rid
     * of. The new key starts from the new default and the old one is removed. */
    rbx_g_taskbox_group_rows = (GetPrivateProfileIntW(L"taskbox", L"rows_by_group", 0, rbx_g_config_path) != 0);
    WritePrivateProfileStringW(L"taskbox", L"rows_by_group", rbx_g_taskbox_group_rows ? L"1" : L"0", rbx_g_config_path);
    WritePrivateProfileStringW(L"taskbox", L"group_rows", NULL, rbx_g_config_path);
}
