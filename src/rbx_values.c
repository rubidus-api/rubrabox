/* The tunable numbers, in one list.
 *
 * Each entry knows how to read itself, how to apply itself, and whether
 * applying it also writes a config file. Keeping that in one table is what lets
 * `show value` and `write value` stay four lines each instead of growing a
 * branch per setting, and it is also the only place that has to change when a
 * new tunable appears. */
#include "rbx_values.h"
#include "rbx_utils.h"
#include "rbx_globals.h"
#include "rbx_config.h"
#include "rbx_command.h"
#include "widgets/rbx_taskbox.h"
#include "widgets/rbx_note.h"
#include "widgets/rbx_clip.h"
#include "widgets/rbx_floater.h"

/* Opacity is stored as a byte because that is what SetLayeredWindowAttributes
 * takes; it is shown as percent because that is what the wheel and the menu
 * have always called it. The two conversions live here and nowhere else. */
static int alpha_to_percent(BYTE alpha)
{
    return ((int)alpha * 100 + 127) / 255;
}

static BYTE percent_to_alpha(int percent)
{
    int alpha = (percent * 255 + 50) / 100;
    if (alpha < RBX_MIN_ALPHA)
        alpha = RBX_MIN_ALPHA;
    if (alpha > RBX_MAX_ALPHA)
        alpha = RBX_MAX_ALPHA;
    return (BYTE)alpha;
}

enum {
    RBX_VALUE_BRIGHTNESS = 1,
    RBX_VALUE_VOLUME,
    RBX_VALUE_FLOATER_ALPHA,
    RBX_VALUE_TASKBOX_ALPHA,
    RBX_VALUE_COMMANDBOX_ALPHA,
    RBX_VALUE_NOTE_ALPHA,
    RBX_VALUE_CLIP_ALPHA,
    RBX_VALUE_NOTE_FONT,
    RBX_VALUE_CLIP_FONT,
    RBX_VALUE_UI_FONT,
    RBX_VALUE_ICON_SIZE,
    RBX_VALUE_FLOATER_FONT,
    RBX_VALUE_CLIP_MAX,
    RBX_VALUE_HISTORY_MAX,
    RBX_VALUE_COUNT_PLUS_ONE
};

static const RbxValueInfo rbx_values[] = {
    {L"brightness", L"%", 0, 100, L"screen brightness, on the display under the pointer"},
    {L"volume", L"%", 0, 100, L"system output volume"},
    {L"floater-alpha", L"%", 30, 100, L"floater opacity"},
    {L"taskbox-alpha", L"%", 30, 100, L"taskbox opacity"},
    {L"commandbox-alpha", L"%", 30, 100, L"command box opacity"},
    {L"note-alpha", L"%", 30, 100, L"note opacity - every editor and the note list"},
    {L"clip-alpha", L"%", 30, 100, L"clipboard window opacity"},
    {L"note-font", L"pt", 8, 72, L"note text size, shared by the list and every editor"},
    {L"clip-font", L"pt", 8, 72, L"clipboard text size"},
    {L"ui-font", L"pt", 8, 72, L"interface text size - buttons, lists, the status line"},
    {L"icon-size", L"pt", 12, 96, L"how big a task icon is drawn"},
    {L"floater-font", L"pt", 8, 200, L"the floater's clock"},
    {L"clip-max", L"", 1, 64, L"how many clipboard entries to keep"},
    {L"history-max", L"", 1, 256, L"how many command lines to remember"},
};

int rbx_value_count(void)
{
    return (int)RBX_ARRAYSIZE(rbx_values);
}

BOOL rbx_value_info(int number, RbxValueInfo *out)
{
    if (!out || number < 1 || number > rbx_value_count())
        return FALSE;
    *out = rbx_values[number - 1];
    return TRUE;
}

BOOL rbx_value_get(int number, int *out)
{
    if (!out)
        return FALSE;
    switch (number) {
    case RBX_VALUE_BRIGHTNESS:
        *out = get_system_brightness();
        return TRUE;
    case RBX_VALUE_VOLUME:
        *out = get_system_volume();
        return TRUE;
    case RBX_VALUE_FLOATER_ALPHA:
        *out = alpha_to_percent(rbx_g_floater_alpha);
        return TRUE;
    case RBX_VALUE_TASKBOX_ALPHA:
        *out = alpha_to_percent(rbx_g_taskbox_alpha);
        return TRUE;
    case RBX_VALUE_COMMANDBOX_ALPHA:
        *out = alpha_to_percent(rbx_g_commandbox_alpha);
        return TRUE;
    case RBX_VALUE_NOTE_ALPHA:
        *out = alpha_to_percent(rbx_document_page_alpha(RBX_DOC_PAGE_NOTE));
        return TRUE;
    case RBX_VALUE_CLIP_ALPHA:
        *out = alpha_to_percent(rbx_document_page_alpha(RBX_DOC_PAGE_CLIP));
        return TRUE;
    case RBX_VALUE_NOTE_FONT:
        *out = rbx_note_font_size();
        return TRUE;
    case RBX_VALUE_CLIP_FONT:
        *out = rbx_clip_font_size();
        return TRUE;
    case RBX_VALUE_UI_FONT:
        *out = rbx_ui_font_point_size();
        return TRUE;
    case RBX_VALUE_ICON_SIZE:
        *out = rbx_taskbox_icon_point_size();
        return TRUE;
    case RBX_VALUE_FLOATER_FONT:
        *out = rbx_g_floater_font_size;
        return TRUE;
    case RBX_VALUE_CLIP_MAX:
        *out = rbx_clip_max();
        return TRUE;
    case RBX_VALUE_HISTORY_MAX:
        *out = rbx_command_history_max();
        return TRUE;
    default:
        return FALSE;
    }
}

BOOL rbx_value_set(int number, int value, BOOL *out_persisted)
{
    RbxValueInfo info;
    if (!rbx_value_info(number, &info))
        return FALSE;
    if (value < info.min)
        value = info.min;
    if (value > info.max)
        value = info.max;

    BOOL persisted = TRUE;
    switch (number) {
    case RBX_VALUE_BRIGHTNESS:
        /* The machine's state, not ours: it is not in any file of ours to save
         * to, and the monitor keeps it. */
        set_system_brightness(value);
        persisted = FALSE;
        break;
    case RBX_VALUE_VOLUME:
        set_system_volume(value);
        persisted = FALSE;
        break;
    case RBX_VALUE_FLOATER_ALPHA:
        rbx_g_floater_alpha = percent_to_alpha(value);
        if (rbx_g_floater_wnd && IsWindow(rbx_g_floater_wnd))
            SetLayeredWindowAttributes(rbx_g_floater_wnd, 0, rbx_g_floater_alpha, LWA_ALPHA);
        save_alpha_config();
        break;
    case RBX_VALUE_TASKBOX_ALPHA:
        set_taskbox_opacity_pct(value); /* applies and saves */
        break;
    case RBX_VALUE_COMMANDBOX_ALPHA:
        rbx_g_commandbox_alpha = percent_to_alpha(value);
        if (rbx_g_commandbox_wnd && IsWindow(rbx_g_commandbox_wnd))
            SetLayeredWindowAttributes(rbx_g_commandbox_wnd, 0, rbx_g_commandbox_alpha, LWA_ALPHA);
        save_commandbox_alpha_config();
        break;
    case RBX_VALUE_NOTE_ALPHA:
        rbx_document_set_page_alpha(RBX_DOC_PAGE_NOTE, percent_to_alpha(value)); /* applies and saves */
        break;
    case RBX_VALUE_CLIP_ALPHA:
        rbx_document_set_page_alpha(RBX_DOC_PAGE_CLIP, percent_to_alpha(value));
        break;
    case RBX_VALUE_NOTE_FONT:
        rbx_note_set_font_size(value); /* note.ini */
        break;
    case RBX_VALUE_CLIP_FONT:
        rbx_clip_set_font_size(value); /* config.ini */
        break;
    case RBX_VALUE_UI_FONT:
        rbx_set_ui_font_point_size(value); /* config.ini, and every window redrawn */
        break;
    case RBX_VALUE_ICON_SIZE:
        rbx_set_taskbox_icon_point_size(value); /* config.ini */
        break;
    case RBX_VALUE_FLOATER_FONT:
        rbx_set_floater_font_size(value); /* config.ini */
        break;
    case RBX_VALUE_CLIP_MAX:
        rbx_clip_set_max(value); /* config.ini */
        break;
    case RBX_VALUE_HISTORY_MAX:
        rbx_command_set_history_max(value); /* config.ini */
        break;
    default:
        return FALSE;
    }

    if (out_persisted)
        *out_persisted = persisted;
    return TRUE;
}

/* A unique leading prefix is enough. Ambiguity returns 0 rather than guessing:
 * picking one of two settings the reader might have meant is worse than making
 * them type another letter. */
int rbx_value_find(const WCHAR *name)
{
    if (!name || !*name)
        return 0;

    size_t len = wcslen(name);
    int match = 0;
    for (int i = 0; i < rbx_value_count(); ++i) {
        if (_wcsnicmp(rbx_values[i].name, name, len) != 0)
            continue;
        if (wcslen(rbx_values[i].name) == len)
            return i + 1; /* exact beats prefix */
        if (match)
            return 0;
        match = i + 1;
    }
    return match;
}
