/* The settings window.
 *
 * A list of rows over three tables that already exist: the switches
 * (rbx_options.c), the numbers (rbx_values.c), and window/function/keys
 * (rbx_keys.c). The window holds no copy of any of them - it reads them when it
 * draws and writes through them when a key is pressed - so it cannot drift out
 * of step with the O menu or the command box, and there is nothing to apply or
 * cancel.
 *
 * The rows are a flat list rather than a tree control. The three levels of a
 * key binding are still visible - the window is a heading, the function is a
 * row, its chords are the row's right-hand column - and a flat list is what
 * lets one pair of arrow keys walk every setting in the program without ever
 * expanding anything. */
#include "rbx_settings.h"
#include "../rbx_utils.h"
#include "../rbx_globals.h"
#include "../rbx_config.h"
#include "../rbx_options.h"
#include "../rbx_values.h"
#include "../rbx_keys.h"
#include "../rbx_clock.h"
#include "rbx_commandbox.h"
#include "rbx_taskbox.h"
#include "rbx_note.h"
#include "rbx_clip.h"
#include <commdlg.h>

#define RBX_SETTINGS_LIST_ID 100
#define RBX_SETTINGS_STATUS_ID 101
#define RBX_SETTINGS_EDIT_ID 102
#define RBX_SETTINGS_FILTER_ID 103

enum {
    RBX_ROW_HEADING = 1,
    RBX_ROW_SPACER,
    RBX_ROW_OPTION,
    RBX_ROW_VALUE,
    RBX_ROW_FONT, /* one of the three families */
    RBX_ROW_KEY,  /* a function */
    RBX_ROW_CHORD, /* one of that function's chords */
    RBX_ROW_CLOCK, /* one of the floater clock's settings, below */
    RBX_ROW_COLOR, /* a window's text or background colour (settings_color_row) */
    RBX_ROW_SCHEME /* [colors] scheme = inanis | plain (D-U6=A) */
};

/* The floater clock's rows. Not rows of the options or the values table because
 * none of them is a switch or a number: two are a choice, one is a
 * colour, and two are text. */
enum {
    RBX_CLOCK_ROW_HOVER = 1,
    RBX_CLOCK_ROW_BLINK,
    RBX_CLOCK_ROW_BLINK_COLOR,
    RBX_CLOCK_ROW_TIME_FORMAT,
    RBX_CLOCK_ROW_DATE_FORMAT,
    RBX_CLOCK_ROW_NAMES
};

/* The three families, and what each is for.
 *
 * Three rather than one because the three jobs disagree about what a good font
 * is. Labels on buttons want the system's interface face. A command line wants
 * fixed pitch, so that what is typed lines up with what was printed - and the
 * settings list is written in it too, for the same reason: these rows are
 * columns. Notes and clipboard entries are prose a reader writes at length,
 * which is neither of those.
 *
 * Nothing here insists on a monospaced font for the middle one. It is offered
 * as the one that should be, and the chooser is the whole of Windows' font
 * list, because someone who wants their notes in a fixed-pitch face or their
 * console in a serif has a reason and it is not this program's business. */
enum {
    RBX_FONT_UI = 1,
    RBX_FONT_MONO,
    RBX_FONT_DOC,
    RBX_FONT_COUNT_PLUS_ONE
};

typedef struct RbxSettingsRow {
    int kind;
    int number; /* option number, value number, or key action */
    int index;  /* RBX_ROW_CHORD: which of the action's chords */
} RbxSettingsRow;

#define RBX_SETTINGS_MAX_ROWS 384

static HWND s_settings_wnd = NULL;
static BYTE s_settings_alpha = 255;
static BOOL s_settings_view_loaded = FALSE;

static RbxSettingsRow s_rows[RBX_SETTINGS_MAX_ROWS];
static int s_row_count = 0;

/* The action waiting for a chord, or 0. While one is waiting the list answers
 * no keys of its own: whatever is pressed next is the binding, which is the
 * only way to bind a key that the list itself uses. */
static int s_capture_action = 0;

/* Set while the chord being pressed is meant to replace one that is already
 * there. The old chord is dropped only once the new one is in, so pressing Esc
 * halfway through leaves the binding exactly as it was. */
static BOOL s_capture_replaces = FALSE;
static RbxChord s_capture_replaced = {0, 0};

/* The format being typed: RBX_CLOCK_FORMAT_TIME or _DATE, or -1 when the edit
 * line is away. While it is up it sits between the list and the status line,
 * and the status line says, at every keystroke, what the text would show or
 * what is wrong with it. */
static int s_edit_which = -1;
/* Set while the edit line is being taken down on purpose, so that losing the
 * focus on its way out is not read as the reader walking away from it. */
static BOOL s_edit_closing = FALSE;

static void settings_fill(HWND hwnd);
static void settings_layout_current(HWND hwnd);
static void settings_describe(HWND hwnd);

BOOL rbx_settings_capturing(void)
{
    return s_capture_action != 0;
}

/* ------------------------------------------------------------------ view */

static void settings_write_int(const WCHAR *key, int value)
{
    WCHAR text[16];
    rbx_wsprintf(text, RBX_ARRAYSIZE(text), L"%d", value);
    WritePrivateProfileStringW(L"settings", key, text, rbx_g_config_path);
}

static void settings_load_view(void)
{
    if (s_settings_view_loaded)
        return;
    s_settings_view_loaded = TRUE;

    int alpha = (int)GetPrivateProfileIntW(L"settings", L"alpha", 255, rbx_g_config_path);
    if (alpha < 32)
        alpha = 32;
    if (alpha > 255)
        alpha = 255;
    s_settings_alpha = (BYTE)alpha;
}

/* The command box's font, not one of this window's own. The two are the same
 * kind of surface - a fixed-pitch page of rows that have to line up in columns -
 * and a settings window in a different face from the console that sets the same
 * settings reads as a different program. Sharing the size means Ctrl+Wheel in
 * either one moves both, which is what "the same font" has to mean to be worth
 * saying. */
/* Bold and underlined: the same font as everything else, wearing the mark that
 * says "this one does something".
 *
 * A settings list is half headings and half things to press, and nothing about
 * the plain text said which was which - a reader had to walk the arrows over a
 * row to find out whether it answered. Underline is the oldest mark in the
 * interface for "actionable", bold survives being read at a glance, and both
 * survive a colour scheme this program does not control. Built beside the
 * ordinary font and thrown away with it. */
static HFONT s_row_font = NULL;
static int s_hover_row = -1;
static int s_measuring_kind = 0;
static BOOL s_filter_empty_refill = FALSE;

static void settings_release_row_font(void)
{
    if (s_row_font) {
        DeleteObject(s_row_font);
        s_row_font = NULL;
    }
}

/* The actionable kinds. */
static BOOL settings_row_is_actionable(int kind)
{
    return kind == RBX_ROW_OPTION || kind == RBX_ROW_VALUE || kind == RBX_ROW_FONT || kind == RBX_ROW_KEY ||
           kind == RBX_ROW_CHORD || kind == RBX_ROW_CLOCK || kind == RBX_ROW_COLOR || kind == RBX_ROW_SCHEME;
}

static int settings_line_height(void)
{
    int px = ABS(rbx_g_commandbox_font_size);
    return (px > 0) ? px : 16;
}

static int settings_item_height_for(HWND hwnd, int kind, BOOL major_heading)
{
    double ws = rbx_window_scale(hwnd);
    if (kind == RBX_ROW_SPACER) {
        int h = SCW(ws, 8);
        return (h < 6) ? 6 : h;
    }
    if (kind == RBX_ROW_HEADING && major_heading)
        return settings_line_height() + SCW(ws, 12);
    return settings_line_height() + SCW(ws, 6);
}

static int settings_row_data_at(HWND list, int lb_index)
{
    if (!list || lb_index < 0)
        return -1;
    LRESULT d = SendMessageW(list, LB_GETITEMDATA, (WPARAM)lb_index, 0);
    if (d == LB_ERR)
        return -1;
    int idx = (int)d;
    return (idx >= 0 && idx < s_row_count) ? idx : -1;
}

static void settings_update_item_heights(HWND hwnd)
{
    HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
    if (!list)
        return;
    int count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
    for (int i = 0; i < count; ++i) {
        int r_idx = settings_row_data_at(list, i);
        int kind = (r_idx >= 0) ? s_rows[r_idx].kind : RBX_ROW_HEADING;
        BOOL major = FALSE;
        if (kind == RBX_ROW_HEADING) {
            WCHAR buf[16] = L"";
            if (SendMessageW(list, LB_GETTEXTLEN, (WPARAM)i, 0) < (LRESULT)RBX_ARRAYSIZE(buf))
                SendMessageW(list, LB_GETTEXT, (WPARAM)i, (LPARAM)buf);
            major = (buf[0] != L'\0' && buf[0] != L' ');
        }
        SendMessageW(list, LB_SETITEMHEIGHT, (WPARAM)i, (LPARAM)settings_item_height_for(hwnd, kind, major));
    }
}

static void settings_apply_font(HWND hwnd)
{
    load_commandbox_font();
    if (!rbx_g_commandbox_font)
        return;

    settings_release_row_font();
    LOGFONTW lf;
    if (GetObjectW(rbx_g_commandbox_font, sizeof(lf), &lf) == sizeof(lf)) {
        lf.lfWeight = FW_BOLD;
        lf.lfUnderline = FALSE;
        s_row_font = CreateFontIndirectW(&lf);
    }

    const int ids[] = {RBX_SETTINGS_LIST_ID, RBX_SETTINGS_STATUS_ID, RBX_SETTINGS_EDIT_ID, RBX_SETTINGS_FILTER_ID};
    for (int i = 0; i < (int)RBX_ARRAYSIZE(ids); ++i) {
        HWND child = GetDlgItem(hwnd, ids[i]);
        if (child)
            SendMessageW(child, WM_SETFONT, (WPARAM)rbx_g_commandbox_font, TRUE);
    }
    settings_update_item_heights(hwnd);
}

/* The filter and the format edit are fields (R1.24): the window paints them
 * (the field colour, a line, the accent while focused), and the one-line edit
 * sits in the middle. Set by settings_layout, in client coordinates; the format
 * field is empty while no format row is being edited. */
static RECT s_settings_filter_field;
static RECT s_settings_edit_field;

static void settings_layout(HWND hwnd, int width, int height)
{
    double ws = rbx_window_scale(hwnd);
    int pad = SCW(ws, 8);
    int margin = SCW(ws, 5);
    if (margin < 3)
        margin = 3;
    int line_h = rbx_font_line_height(hwnd, rbx_g_commandbox_font);
    int status_h = rbx_calc_field_row(line_h, margin, settings_line_height() + SCW(ws, 10));
    int filter_h = rbx_calc_field_row(line_h, margin, settings_line_height() + SCW(ws, 8));
    if (filter_h < SCW(ws, 28))
        filter_h = SCW(ws, 28);

    HWND filter = GetDlgItem(hwnd, RBX_SETTINGS_FILTER_ID);
    HWND status = GetDlgItem(hwnd, RBX_SETTINGS_STATUS_ID);
    HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
    HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);

    int edit_h = (s_edit_which >= 0) ? status_h + pad : 0;
    int list_top = pad * 2 + filter_h;
    int list_h = height - list_top - status_h - edit_h - pad * 2;
    if (list_h < 0)
        list_h = 0;
    int inner_w = (width - pad * 2 > 0) ? width - pad * 2 : 0;

    int text_margin = SCW(ws, 4);
    SetRect(&s_settings_filter_field, pad, pad, pad + inner_w, pad + filter_h);
    RECT inner = s_settings_filter_field;
    InflateRect(&inner, -1, -1);
    rbx_place_field_edit(filter, &inner, line_h, text_margin);
    if (list)
        MoveWindow(list, pad, list_top, inner_w, list_h, TRUE);
    SetRectEmpty(&s_settings_edit_field);
    if (edit && edit_h > 0) {
        SetRect(&s_settings_edit_field, pad, list_top + list_h + pad, pad + inner_w, list_top + list_h + pad + status_h);
        inner = s_settings_edit_field;
        InflateRect(&inner, -1, -1);
        rbx_place_field_edit(edit, &inner, line_h, text_margin);
    }
    InvalidateRect(hwnd, NULL, TRUE); /* the fields are painted by the window */
    if (status)
        MoveWindow(status, pad, list_top + list_h + pad + edit_h, inner_w, status_h, TRUE);
}

static void settings_say(HWND hwnd, const WCHAR *text)
{
    HWND status = GetDlgItem(hwnd, RBX_SETTINGS_STATUS_ID);
    if (status)
        SetWindowTextW(status, text ? text : L"");
}

/* ------------------------------------------------------------------ fonts */

/* What a font row says: its name, the family it is set to, and the size that
 * goes with it. NULL for a number nothing answers to. */
static const WCHAR *settings_font_row(int which, WCHAR *family, size_t family_cch, int *out_points)
{
    switch (which) {
    case RBX_FONT_UI:
        StringCchCopyW(family, family_cch, rbx_g_font_name);
        *out_points = rbx_ui_font_point_size();
        return L"Interface (buttons, lists, floater)";
    case RBX_FONT_MONO:
        StringCchCopyW(family, family_cch, rbx_g_commandbox_font_name);
        *out_points = rbx_commandbox_font_point_size();
        return L"Command box and this window";
    case RBX_FONT_DOC:
        StringCchCopyW(family, family_cch, rbx_g_doc_font_name);
        *out_points = rbx_note_font_size();
        return L"Notes and clipboard";
    default:
        return NULL;
    }
}

/* Windows' own font chooser, seeded with the family that row is set to.
 *
 * Its own, rather than a list of families of our making: the system dialog
 * knows what is installed, previews it, and is the box every other program on
 * the machine shows for this. A home-made list would be a worse copy of it that
 * also had to be maintained. */
static BOOL settings_choose_font(HWND hwnd, int which)
{
    WCHAR family[LF_FACESIZE];
    int points = 0;
    if (!settings_font_row(which, family, RBX_ARRAYSIZE(family), &points))
        return FALSE;

    LOGFONTW lf;
    SecureZeroMemory(&lf, sizeof(lf));
    StringCchCopyW(lf.lfFaceName, RBX_ARRAYSIZE(lf.lfFaceName), family);
    lf.lfCharSet = DEFAULT_CHARSET;
    /* Points to the logical units the dialog speaks, through the screen's own
     * resolution - the same conversion the dialog will undo on the way out. */
    HDC dc = GetDC(hwnd);
    if (dc) {
        lf.lfHeight = -MulDiv(points, GetDeviceCaps(dc, LOGPIXELSY), 72);
        ReleaseDC(hwnd, dc);
    } else {
        lf.lfHeight = -points;
    }

    CHOOSEFONTW cf;
    SecureZeroMemory(&cf, sizeof(cf));
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = hwnd;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS;
    if (which == RBX_FONT_MONO) {
        /* Offered, not enforced: the list still holds everything, this only
         * decides which half of it the reader is looking at first. */
        cf.Flags |= CF_FIXEDPITCHONLY;
    }

    if (!ChooseFontW(&cf))
        return FALSE; /* cancelled, or the dialog would not open */

    int chosen_points = cf.iPointSize / 10; /* the dialog answers in tenths */
    if (chosen_points <= 0)
        chosen_points = points;

    switch (which) {
    case RBX_FONT_UI:
        StringCchCopyW(rbx_g_font_name, RBX_ARRAYSIZE(rbx_g_font_name), lf.lfFaceName);
        save_font_name_config();
        rbx_set_ui_font_point_size(chosen_points); /* saves, rebuilds, redraws */
        break;
    case RBX_FONT_MONO:
        StringCchCopyW(rbx_g_commandbox_font_name, LF_FACESIZE, lf.lfFaceName);
        rbx_commandbox_set_font_point_size(chosen_points); /* saves and reloads the font */
        settings_apply_font(hwnd);
        settings_layout_current(hwnd);
        break;
    case RBX_FONT_DOC:
        StringCchCopyW(rbx_g_doc_font_name, RBX_ARRAYSIZE(rbx_g_doc_font_name), lf.lfFaceName);
        save_font_name_config();
        rbx_note_set_font_size(chosen_points);
        rbx_clip_set_font_size(chosen_points);
        /* Those two do nothing when the size is the one already in use, and a
         * different family at the same size is the usual choice. */
        rbx_note_fonts_changed();
        rbx_clip_fonts_changed();
        break;
    default:
        return FALSE;
    }

    return TRUE;
}

/* ------------------------------------------------------------------ rows */

static void settings_add_row_at(HWND list, int kind, int number, int index, const WCHAR *text)
{
    if (s_row_count >= RBX_SETTINGS_MAX_ROWS)
        return;
    s_rows[s_row_count].kind = kind;
    s_rows[s_row_count].number = number;
    s_rows[s_row_count].index = index;
    s_measuring_kind = (kind == RBX_ROW_HEADING && text && text[0] != L'\0' && text[0] != L' ')
                           ? RBX_ROW_HEADING
                           : ((kind == RBX_ROW_SPACER) ? RBX_ROW_SPACER : RBX_ROW_OPTION);
    int lb_idx = (int)SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)text);
    if (lb_idx >= 0)
        SendMessageW(list, LB_SETITEMDATA, (WPARAM)lb_idx, (LPARAM)s_row_count);
    ++s_row_count;
}

static void settings_add_row(HWND list, int kind, int number, const WCHAR *text)
{
    settings_add_row_at(list, kind, number, 0, text);
}

static BOOL settings_matches_filter(const WCHAR *needle, const WCHAR *haystack)
{
    if (!needle || !needle[0])
        return TRUE;
    return haystack && StrStrIW(haystack, needle) != NULL;
}

static void settings_fill_clock(HWND list, const WCHAR *filter)
{
    BOOL filtering = (filter && filter[0] != L'\0');
    BOOL added_heading = FALSE;

    WCHAR rows_txt[6][256];
    int row_nums[6] = {RBX_CLOCK_ROW_HOVER, RBX_CLOCK_ROW_BLINK, RBX_CLOCK_ROW_BLINK_COLOR, RBX_CLOCK_ROW_TIME_FORMAT,
                       RBX_CLOCK_ROW_DATE_FORMAT, RBX_CLOCK_ROW_NAMES};
    StringCchPrintfW(rows_txt[0], RBX_ARRAYSIZE(rows_txt[0]), L"   %-34ls %ls", L"Open the Taskbox from the Floater",
                     rbx_clock_hover_mode_text(rbx_clock_hover_mode()));
    StringCchPrintfW(rows_txt[1], RBX_ARRAYSIZE(rows_txt[1]), L"   %-34ls %ls", L"Change Hour/Minute Colour (0.5s)",
                     rbx_clock_blink() ? L"on" : L"off");
    COLORREF color = rbx_clock_blink_color();
    StringCchPrintfW(rows_txt[2], RBX_ARRAYSIZE(rows_txt[2]), L"   %-34ls #%02X%02X%02X", L"Colour to Change To",
                     GetRValue(color), GetGValue(color), GetBValue(color));
    StringCchPrintfW(rows_txt[3], RBX_ARRAYSIZE(rows_txt[3]), L"   %-34ls %ls",
                     rbx_clock_format_label(RBX_CLOCK_FORMAT_TIME), rbx_clock_format(RBX_CLOCK_FORMAT_TIME));
    StringCchPrintfW(rows_txt[4], RBX_ARRAYSIZE(rows_txt[4]), L"   %-34ls %ls",
                     rbx_clock_format_label(RBX_CLOCK_FORMAT_DATE), rbx_clock_format(RBX_CLOCK_FORMAT_DATE));

    StringCchPrintfW(rows_txt[5], RBX_ARRAYSIZE(rows_txt[5]), L"   %-34ls %ls", L"Day and Month Names",
                     rbx_clock_names_text(rbx_clock_names()));

    for (int i = 0; i < (int)RBX_ARRAYSIZE(row_nums); ++i) {
        if (!settings_matches_filter(filter, rows_txt[i]))
            continue;
        if (!added_heading) {
            if (!filtering)
                settings_add_row(list, RBX_ROW_SPACER, 0, L"");
            settings_add_row(list, RBX_ROW_HEADING, 0, L"FLOATER CLOCK");
            added_heading = TRUE;
        }
        settings_add_row(list, RBX_ROW_CLOCK, row_nums[i], rows_txt[i]);
    }

    if (!filtering) {
        static const WCHAR *const help[] = {
            L"     Format codes, as in strftime (up to 32 characters):",
            L"       %H  hour 00-23          %I  hour 01-12",
            L"       %M  minute 00-59        %S  second 00-59",
            L"       %p  AM / PM             %j  day of year 001-366",
            L"       %Y  year 2026           %y  year 26",
            L"       %m  month 01-12         %d  day 01-31",
            L"       %b  Jan                 %B  January",
            L"       %a  Sun                 %A  Sunday",
            L"       %e  day, space padded   %%  a percent sign",
            L"       %-d drops the padding: 6, not 06 (numbers only).",
            L"       Other text is shown as typed.",
            L"       Example: %Y-%m-%d (%a) %I:%M %p",
        };
        for (size_t i = 0; i < RBX_ARRAYSIZE(help); ++i)
            settings_add_row(list, RBX_ROW_HEADING, 0, help[i]);
    }
}

static int settings_color_row_number(int page, int which)
{
    return (page - 1) * 2 + which + 1;
}

static void settings_color_row(int number, int *page, int *which)
{
    *page = (number - 1) / 2 + 1;
    *which = (number - 1) % 2;
}

static COLORREF settings_color_row_effective(int number)
{
    int page, which;
    settings_color_row(number, &page, &which);
    RbxDocumentColors now = rbx_document_colors_for(page);
    return (which == RBX_DOC_COLOR_BG) ? now.bg : now.text;
}

static void settings_fill_colors(HWND list, const WCHAR *filter)
{
    WCHAR line[256];
    WCHAR label[64];
    BOOL filtering = (filter && filter[0] != L'\0');
    BOOL added_heading = FALSE;

    StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls %ls", L"Color Scheme",
                     (rbx_g_color_scheme_kind == RBX_SCHEME_PLAIN) ? L"plain" : L"inanis");
    if (settings_matches_filter(filter, line)) {
        if (!filtering)
            settings_add_row(list, RBX_ROW_SPACER, 0, L"");
        settings_add_row(list, RBX_ROW_HEADING, 0, L"WINDOW COLOURS");
        added_heading = TRUE;
        settings_add_row(list, RBX_ROW_SCHEME, 0, line);
    }

    for (int page = RBX_DOC_PAGE_OTHER + 1; page < RBX_DOC_PAGE_COUNT; ++page) {
        for (int which = RBX_DOC_COLOR_TEXT; which <= RBX_DOC_COLOR_BG; ++which) {
            COLORREF color;
            StringCchPrintfW(label, RBX_ARRAYSIZE(label), L"%ls %ls", rbx_document_page_name(page),
                             (which == RBX_DOC_COLOR_BG) ? L"Background" : L"Text");
            if (rbx_document_page_color(page, which, &color))
                StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls #%02X%02X%02X", label, GetRValue(color),
                                 GetGValue(color), GetBValue(color));
            else
                StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls theme", label);
            if (!settings_matches_filter(filter, line))
                continue;
            if (!added_heading) {
                if (!filtering)
                    settings_add_row(list, RBX_ROW_SPACER, 0, L"");
                settings_add_row(list, RBX_ROW_HEADING, 0, L"WINDOW COLOURS");
                added_heading = TRUE;
            }
            settings_add_row(list, RBX_ROW_COLOR, settings_color_row_number(page, which), line);
        }
    }
}

static void settings_fill(HWND hwnd)
{
    HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
    if (!list)
        return;

    WCHAR filter[128];
    filter[0] = L'\0';
    HWND f_wnd = GetDlgItem(hwnd, RBX_SETTINGS_FILTER_ID);
    if (f_wnd)
        GetWindowTextW(f_wnd, filter, (int)RBX_ARRAYSIZE(filter));
    BOOL filtering = (filter[0] != L'\0');

    int selected = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
    int top = (int)SendMessageW(list, LB_GETTOPINDEX, 0, 0);

    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    s_row_count = 0;

    WCHAR line[256];

    {
        BOOL added_h = FALSE;
        for (int i = 1; i <= rbx_option_count(); ++i) {
            RbxOptionInfo info;
            if (!rbx_option_info(i, &info))
                continue;
            const WCHAR *state = !info.available
                                     ? (info.unavailable_note ? info.unavailable_note : L"unavailable")
                                     : (rbx_option_get(i) ? L"on" : L"off");
            StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls %ls", info.label, state);
            if (!settings_matches_filter(filter, line))
                continue;
            if (!added_h) {
                settings_add_row(list, RBX_ROW_HEADING, 0, L"OPTIONS");
                added_h = TRUE;
            }
            settings_add_row(list, RBX_ROW_OPTION, i, line);
        }
    }

    settings_fill_clock(list, filter);

    {
        BOOL added_h = FALSE;
        for (int i = 1; i < RBX_FONT_COUNT_PLUS_ONE; ++i) {
            WCHAR family[LF_FACESIZE];
            int points = 0;
            const WCHAR *label = settings_font_row(i, family, RBX_ARRAYSIZE(family), &points);
            if (!label)
                continue;
            StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls %ls %dpt", label, family, points);
            if (!settings_matches_filter(filter, line))
                continue;
            if (!added_h) {
                if (!filtering)
                    settings_add_row(list, RBX_ROW_SPACER, 0, L"");
                settings_add_row(list, RBX_ROW_HEADING, 0, L"FONTS");
                added_h = TRUE;
            }
            settings_add_row(list, RBX_ROW_FONT, i, line);
        }
    }

    {
        BOOL added_h = FALSE;
        for (int i = 1; i <= rbx_value_count(); ++i) {
            RbxValueInfo info;
            int value = 0;
            if (!rbx_value_info(i, &info) || !rbx_value_get(i, &value))
                continue;
            StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls %d%ls   (%d-%d)", info.name, value, info.unit,
                             info.min, info.max);
            if (!settings_matches_filter(filter, line))
                continue;
            if (!added_h) {
                if (!filtering)
                    settings_add_row(list, RBX_ROW_SPACER, 0, L"");
                settings_add_row(list, RBX_ROW_HEADING, 0, L"VALUES");
                added_h = TRUE;
            }
            settings_add_row(list, RBX_ROW_VALUE, i, line);
        }
    }

    settings_fill_colors(list, filter);

    int last_context = 0;
    BOOL ctx_heading = FALSE;
    for (int action = 1; action <= rbx_key_action_count(); ++action) {
        RbxKeyActionInfo info;
        if (!rbx_key_action_info(action, &info))
            continue;

        if (info.context != last_context) {
            last_context = info.context;
            ctx_heading = FALSE;
        }

        int count = rbx_key_binding_count(action);
        StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"   %-34ls %ls", info.label,
                         (s_capture_action == action && !s_capture_replaces)
                             ? L"[press a key, Esc to stop]"
                             : (count ? L"" : L"(no key)"));
        BOOL match_key = settings_matches_filter(filter, line);
        BOOL match_chord = FALSE;
        for (int i = 0; i < count && !match_chord; ++i) {
            RbxChord chord;
            WCHAR text[64];
            if (rbx_key_binding_chord(action, i, &chord) && rbx_key_chord_text(chord, text, RBX_ARRAYSIZE(text)) &&
                settings_matches_filter(filter, text))
                match_chord = TRUE;
        }
        if (!match_key && !match_chord)
            continue;

        if (!ctx_heading) {
            WCHAR hdr[128];
            if (!filtering)
                settings_add_row(list, RBX_ROW_SPACER, 0, L"");
            StringCchPrintfW(hdr, RBX_ARRAYSIZE(hdr), L"KEYS - %ls (%ls)", rbx_key_context_name(info.context),
                             rbx_key_context_summary(info.context));
            settings_add_row(list, RBX_ROW_HEADING, 0, hdr);
            ctx_heading = TRUE;
        }
        settings_add_row(list, RBX_ROW_KEY, action, line);

        for (int i = 0; i < count; ++i) {
            RbxChord chord;
            WCHAR text[64];
            if (!rbx_key_binding_chord(action, i, &chord) || !rbx_key_chord_text(chord, text, RBX_ARRAYSIZE(text)))
                continue;
            if (s_capture_action == action && s_capture_replaces && s_capture_replaced.vk == chord.vk &&
                s_capture_replaced.mods == chord.mods)
                StringCchCopyW(text, RBX_ARRAYSIZE(text), L"[press the key that replaces it, Esc to stop]");
            StringCchPrintfW(line, RBX_ARRAYSIZE(line), L"        %ls", text);
            settings_add_row_at(list, RBX_ROW_CHORD, action, i, line);
        }
    }

    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, NULL, TRUE);

    int lb_count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
    if (lb_count > 0) {
        if (selected < 0)
            selected = 0;
        if (selected >= lb_count)
            selected = lb_count - 1;
        SendMessageW(list, LB_SETCURSEL, (WPARAM)selected, 0);
        if (top >= 0 && top < lb_count)
            SendMessageW(list, LB_SETTOPINDEX, (WPARAM)top, 0);
    }
    s_filter_empty_refill = (lb_count == 0);
    (void)s_filter_empty_refill;
}

static BOOL settings_selected_row(HWND hwnd, RbxSettingsRow *out)
{
    HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
    if (!list || !out)
        return FALSE;
    int sel = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
    int r_idx = settings_row_data_at(list, sel);
    if (r_idx < 0)
        return FALSE;
    *out = s_rows[r_idx];
    return TRUE;
}

/* The line under the list says what the row under the cursor answers to. A
 * window whose keys differ per row has to say which ones, where the eye already
 * is, or they are keys nobody finds. */
/* The layout, re-run for the window as it is. Choosing a different fixed-pitch
 * size changes the height of the status line, and the list has to give up the
 * space for it. */
static void settings_layout_current(HWND hwnd)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    settings_layout(hwnd, rc.right, rc.bottom);
}

static void settings_describe(HWND hwnd)
{
    RbxSettingsRow row;
    if (s_edit_which >= 0)
        return; /* the status line belongs to the format being typed */
    if (s_capture_action) {
        settings_say(hwnd, L"Press the chord to add.  Esc cancels.");
        return;
    }
    if (!settings_selected_row(hwnd, &row)) {
        settings_say(hwnd, L"Up/Down to walk the list.");
        return;
    }

    switch (row.kind) {
    case RBX_ROW_OPTION:
        settings_say(hwnd, L"Enter or Space switches it.");
        break;
    case RBX_ROW_VALUE:
        settings_say(hwnd, L"Left/Right changes it - by 5 for a percentage, by 1 otherwise.");
        break;
    case RBX_ROW_FONT:
        settings_say(hwnd, L"Enter, Space or a double click opens the font dialog: family and size.");
        break;
    case RBX_ROW_KEY:
        settings_say(hwnd, L"Enter adds a key.  Del takes them all away, R restores the default.");
        break;
    case RBX_ROW_CHORD:
        settings_say(hwnd, L"Del removes this key.  Enter replaces it with the next one you press.");
        break;
    case RBX_ROW_COLOR:
        settings_say(hwnd, rbx_g_is_high_contrast
                               ? L"Enter picks the colour, R follows the theme.  High contrast is on: its colours win."
                               : L"Enter picks the colour.  R follows the theme again.");
        break;
    case RBX_ROW_SCHEME:
        settings_say(hwnd, L"Enter, Space or Left/Right toggles Inanis / Plain scheme.  R restores Inanis.");
        break;
    case RBX_ROW_CLOCK:
        switch (row.number) {
        case RBX_CLOCK_ROW_HOVER:
            settings_say(hwnd, L"Left/Right or Enter: click only, or hover on the minutes, the hours, or both.");
            break;
        case RBX_CLOCK_ROW_NAMES:
            settings_say(hwnd, L"Left/Right or Enter: English or Korean for %a %A %b %B.  R restores English.");
            break;
        case RBX_CLOCK_ROW_BLINK:
            settings_say(hwnd, L"Enter or Space switches it.");
            break;
        case RBX_CLOCK_ROW_BLINK_COLOR:
            settings_say(hwnd, L"Enter picks the colour.  R restores the default.");
            break;
        default: {
            int which = (row.number == RBX_CLOCK_ROW_TIME_FORMAT) ? RBX_CLOCK_FORMAT_TIME : RBX_CLOCK_FORMAT_DATE;
            WCHAR preview[RBX_TIMEFMT_OUT_CCH];
            WCHAR text[200];
            rbx_clock_preview(rbx_clock_format(which), preview, (int)RBX_ARRAYSIZE(preview));
            StringCchPrintfW(text, RBX_ARRAYSIZE(text), L"Enter edits, R restores the default.   Now: %ls", preview);
            settings_say(hwnd, text);
            break;
        }
        }
        break;
    default:
        settings_say(hwnd, L"Up/Down to walk the list.");
        break;
    }
}

/* ------------------------------------------------------------- the actions */

static void settings_toggle_option(HWND hwnd, int number)
{
    const WCHAR *message = NULL;
    if (!rbx_option_set(number, rbx_option_get(number) ? FALSE : TRUE, &message)) {
        settings_say(hwnd, message ? message : L"That option cannot be changed here.");
        return;
    }
    settings_fill(hwnd);
    if (message)
        settings_say(hwnd, message);
}

static void settings_step_value(HWND hwnd, int number, int direction)
{
    RbxValueInfo info;
    int value = 0;
    if (!rbx_value_info(number, &info) || !rbx_value_get(number, &value))
        return;

    /* Percentages move by five. A opacity that took twenty presses to cross the
     * range would be a number nobody sets from the keyboard. */
    int step = (info.unit && wcscmp(info.unit, L"%") == 0) ? 5 : 1;
    rbx_value_set(number, value + direction * step, NULL);
    settings_fill(hwnd);

    int now = 0;
    rbx_value_get(number, &now);
    WCHAR text[128];
    StringCchPrintfW(text, RBX_ARRAYSIZE(text), L"%ls  %d%ls", info.name, now, info.unit);
    settings_say(hwnd, text);
}

/* ------------------------------------------------------- the floater clock */

static int settings_clock_row_format(int number)
{
    if (number == RBX_CLOCK_ROW_TIME_FORMAT)
        return RBX_CLOCK_FORMAT_TIME;
    if (number == RBX_CLOCK_ROW_DATE_FORMAT)
        return RBX_CLOCK_FORMAT_DATE;
    return -1;
}

/* What the text in the edit line would do, said on the status line: the
 * rendered result when it is a format, the fault and its column when it is not.
 * Returns the error, so the commit can use the same answer. */
static RbxTimefmtError settings_edit_judge(HWND hwnd, WCHAR *text, int text_cch, int *err_pos)
{
    HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
    text[0] = L'\0';
    /* The control is limited to RBX_TIMEFMT_MAX_FORMAT characters, but a limit
     * on a control is a courtesy to the typist rather than a guarantee: the
     * length is asked for first, and a text that would not fit the buffer is
     * refused without being copied. */
    int length = edit ? GetWindowTextLengthW(edit) : 0;
    if (length >= text_cch) {
        *err_pos = RBX_TIMEFMT_MAX_FORMAT;
        return RBX_TIMEFMT_TOO_LONG;
    }
    if (edit)
        GetWindowTextW(edit, text, text_cch);
    return rbx_timefmt_validate(text, err_pos);
}

static void settings_edit_report(HWND hwnd)
{
    WCHAR text[RBX_TIMEFMT_MAX_FORMAT + 2];
    WCHAR message[200];
    int err_pos = 0;
    RbxTimefmtError error = settings_edit_judge(hwnd, text, (int)RBX_ARRAYSIZE(text), &err_pos);

    if (error == RBX_TIMEFMT_OK) {
        WCHAR preview[RBX_TIMEFMT_OUT_CCH];
        rbx_clock_preview(text, preview, (int)RBX_ARRAYSIZE(preview));
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"Enter keeps it, Esc cancels.   -> %ls", preview);
    } else if (error == RBX_TIMEFMT_EMPTY || error == RBX_TIMEFMT_BLANK || error == RBX_TIMEFMT_OUTPUT) {
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"Not usable: %ls.", rbx_timefmt_error_text(error));
    } else {
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"Not usable, character %d: %ls.", err_pos + 1,
                         rbx_timefmt_error_text(error));
    }
    settings_say(hwnd, message);
}

static void settings_edit_end(HWND hwnd)
{
    if (s_edit_which < 0)
        return;
    HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
    HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);

    s_edit_closing = TRUE;
    s_edit_which = -1;
    if (edit)
        ShowWindow(edit, SW_HIDE);
    settings_layout_current(hwnd);
    if (list && GetForegroundWindow() == hwnd)
        SetFocus(list);
    s_edit_closing = FALSE;
}

static void settings_edit_begin(HWND hwnd, int which)
{
    HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
    if (!edit || which < 0 || which >= RBX_CLOCK_FORMAT_COUNT)
        return;

    s_edit_which = which;
    SendMessageW(edit, EM_SETLIMITTEXT, (WPARAM)RBX_TIMEFMT_MAX_FORMAT, 0);
    SetWindowTextW(edit, rbx_clock_format(which));
    settings_layout_current(hwnd);
    ShowWindow(edit, SW_SHOW);
    SetFocus(edit);
    SendMessageW(edit, EM_SETSEL, 0, -1);
    settings_edit_report(hwnd);
}

static void settings_edit_commit(HWND hwnd)
{
    int which = s_edit_which;
    if (which < 0)
        return;

    WCHAR text[RBX_TIMEFMT_MAX_FORMAT + 2];
    int err_pos = 0;
    RbxTimefmtError error = settings_edit_judge(hwnd, text, (int)RBX_ARRAYSIZE(text), &err_pos);
    int result = (error == RBX_TIMEFMT_OK) ? rbx_clock_set_format(which, text, &err_pos) : (int)error;

    if (result != RBX_CLOCK_SET_OK) {
        /* Refused: the line stays up with the fault selected, and the format
         * in use is the one it was. */
        HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
        if (result == RBX_CLOCK_SET_NOT_KEPT) {
            settings_say(hwnd, L"Not kept: the settings file did not hand that text back unchanged.");
        } else {
            settings_edit_report(hwnd);
            if (edit)
                SendMessageW(edit, EM_SETSEL, (WPARAM)err_pos, (LPARAM)(err_pos + 1));
        }
        MessageBeep(MB_ICONWARNING);
        return;
    }

    settings_edit_end(hwnd);
    settings_fill(hwnd);

    WCHAR preview[RBX_TIMEFMT_OUT_CCH];
    WCHAR message[200];
    rbx_clock_preview(rbx_clock_format(which), preview, (int)RBX_ARRAYSIZE(preview));
    StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls: %ls   -> %ls", rbx_clock_format_label(which),
                     rbx_clock_format(which), preview);
    settings_say(hwnd, message);
}

static void settings_edit_cancel(HWND hwnd)
{
    if (s_edit_which < 0)
        return;
    settings_edit_end(hwnd);
    settings_describe(hwnd);
}

static LRESULT CALLBACK settings_edit_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param,
                                                    UINT_PTR subclass_id, DWORD_PTR ref_data)
{
    (void)subclass_id;
    (void)ref_data;
    HWND parent = GetParent(hwnd);

    if (msg == WM_KEYDOWN && w_param == VK_RETURN) {
        settings_edit_commit(parent);
        return 0;
    }
    if (msg == WM_KEYDOWN && w_param == VK_ESCAPE) {
        settings_edit_cancel(parent);
        return 0;
    }
    /* The characters those two keys also produce: a single-line edit answers
     * them with a beep. */
    if (msg == WM_CHAR && (w_param == L'\r' || w_param == L'\n' || w_param == 0x1B))
        return 0;
    if (msg == WM_KILLFOCUS && !s_edit_closing && s_edit_which >= 0) {
        /* Walking away is not agreeing: nothing typed is kept. */
        LRESULT result = DefSubclassProc(hwnd, msg, w_param, l_param);
        settings_edit_cancel(parent);
        return result;
    }
    return DefSubclassProc(hwnd, msg, w_param, l_param);
}

/* Windows' own colour chooser, seeded with the colour in use, for the same
 * reason the fonts use Windows' font chooser. */
static BOOL settings_choose_blink_color(HWND hwnd)
{
    static COLORREF s_custom[16];

    CHOOSECOLORW cc;
    SecureZeroMemory(&cc, sizeof(cc));
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.rgbResult = rbx_clock_blink_color();
    cc.lpCustColors = s_custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN | CC_ANYCOLOR;
    if (!ChooseColorW(&cc))
        return FALSE; /* cancelled, or the dialog would not open */

    rbx_clock_set_blink_color(cc.rgbResult);
    return TRUE;
}

/* A WINDOW COLOURS row: Enter or Space opens Windows' colour chooser seeded with
 * the colour the window shows now; R hands the colour back to the theme. */
static BOOL settings_color_row_command(HWND hwnd, int number, UINT vk)
{
    static COLORREF s_custom[16];
    int page, which;
    settings_color_row(number, &page, &which);
    WCHAR message[200];

    if (vk == 'R') {
        rbx_document_set_page_color(page, which, FALSE, 0);
        settings_fill(hwnd);
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls %ls: follows the theme.", rbx_document_page_name(page),
                         (which == RBX_DOC_COLOR_BG) ? L"background" : L"text");
        settings_say(hwnd, message);
        return TRUE;
    }
    if (vk != VK_RETURN && vk != VK_SPACE)
        return FALSE;

    CHOOSECOLORW cc;
    SecureZeroMemory(&cc, sizeof(cc));
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.rgbResult = settings_color_row_effective(number);
    cc.lpCustColors = s_custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN | CC_ANYCOLOR;
    if (!ChooseColorW(&cc))
        return TRUE; /* cancelled: nothing changes */

    rbx_document_set_page_color(page, which, TRUE, cc.rgbResult);
    settings_fill(hwnd);
    settings_describe(hwnd);
    return TRUE;
}

/* A floater-clock row and the key pressed on it. Enter and Space are the row's
 * own act; Left and Right walk the choice of four; R is back to the default. */
static BOOL settings_clock_row_command(HWND hwnd, int number, UINT vk)
{
    BOOL act = (vk == VK_RETURN || vk == VK_SPACE);
    WCHAR message[200];

    switch (number) {
    case RBX_CLOCK_ROW_HOVER: {
        if (!act && vk != VK_LEFT && vk != VK_RIGHT)
            return FALSE;
        int mode = (int)rbx_clock_hover_mode();
        mode += (vk == VK_LEFT) ? RBX_HOVER_MODE_COUNT - 1 : 1;
        mode %= RBX_HOVER_MODE_COUNT;
        rbx_clock_set_hover_mode((RbxHoverMode)mode);
        settings_fill(hwnd);
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"Taskbox opens from the floater: %ls",
                         rbx_clock_hover_mode_text(rbx_clock_hover_mode()));
        settings_say(hwnd, message);
        return TRUE;
    }
    case RBX_CLOCK_ROW_NAMES: {
        if (!act && vk != VK_LEFT && vk != VK_RIGHT && vk != 'R')
            return FALSE;
        int names = (rbx_clock_names() + 1) % RBX_TIMEFMT_NAMES_COUNT;
        if (vk == 'R')
            names = RBX_TIMEFMT_NAMES_ENGLISH;
        rbx_clock_set_names(names);
        settings_fill(hwnd);
        WCHAR preview[RBX_TIMEFMT_OUT_CCH];
        rbx_clock_preview(rbx_clock_format(RBX_CLOCK_FORMAT_DATE), preview, (int)RBX_ARRAYSIZE(preview));
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"Day and month names: %ls   -> %ls",
                         rbx_clock_names_text(rbx_clock_names()), preview);
        settings_say(hwnd, message);
        return TRUE;
    }
    case RBX_CLOCK_ROW_BLINK:
        if (!act)
            return FALSE;
        rbx_clock_set_blink(!rbx_clock_blink());
        settings_fill(hwnd);
        settings_say(hwnd, rbx_clock_blink() ? L"Clock: hours and minutes change colour every half second"
                                            : L"Clock: one colour");
        return TRUE;
    case RBX_CLOCK_ROW_BLINK_COLOR:
        if (vk == 'R') {
            rbx_clock_reset_blink_color();
            settings_fill(hwnd);
            settings_say(hwnd, L"Colour back to its default.");
            return TRUE;
        }
        if (!act)
            return FALSE;
        if (settings_choose_blink_color(hwnd)) {
            settings_fill(hwnd);
            settings_describe(hwnd);
        }
        return TRUE;
    case RBX_CLOCK_ROW_TIME_FORMAT:
    case RBX_CLOCK_ROW_DATE_FORMAT: {
        int which = settings_clock_row_format(number);
        if (vk == 'R') {
            int result = rbx_clock_set_format(which, rbx_clock_default_format(which), NULL);
            settings_fill(hwnd);
            StringCchPrintfW(message, RBX_ARRAYSIZE(message),
                             (result == RBX_CLOCK_SET_OK) ? L"%ls back to its default: %ls"
                                                         : L"%ls could not be written; it stays %ls",
                             rbx_clock_format_label(which), rbx_clock_format(which));
            settings_say(hwnd, message);
            return TRUE;
        }
        if (!act)
            return FALSE;
        settings_edit_begin(hwnd, which);
        return TRUE;
    }
    default:
        return FALSE;
    }
}

static void settings_capture_chord(HWND hwnd, UINT vk)
{
    int action = s_capture_action;
    RbxKeyActionInfo info;
    if (!action || !rbx_key_action_info(action, &info)) {
        s_capture_action = 0;
        return;
    }

    /* A modifier on its own is half a chord: keep waiting rather than binding
     * "Ctrl" to anything. */
    if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN)
        return;

    /* The keys that move a selection are not available to bind. They are the
     * same four directions in the taskbox grid, in this list, and in the tab
     * box - the language of "where am I" rather than functions - and binding
     * one would make the window it was bound in impossible to walk. Held with
     * Ctrl or Alt they are chords like any other and pass straight through. */
    {
        RbxChord pressed = {vk, rbx_key_current_mods()};
        if (rbx_key_is_navigation(pressed)) {
            settings_say(hwnd, L"Arrows and WASD move the selection, so they take no binding of their own.  "
                               L"Try another key, or hold Ctrl or Alt.");
            return;
        }
    }

    if (vk == VK_ESCAPE) {
        s_capture_action = 0;
        s_capture_replaces = FALSE;
        settings_fill(hwnd);
        settings_say(hwnd, L"Nothing changed.");
        return;
    }

    RbxChord chord = {vk, rbx_key_current_mods()};
    WCHAR text[64];
    if (!rbx_key_chord_text(chord, text, RBX_ARRAYSIZE(text))) {
        s_capture_action = 0;
        s_capture_replaces = FALSE;
        settings_fill(hwnd);
        settings_say(hwnd, L"That key has no name this program can write down.");
        return;
    }

    s_capture_action = 0;
    BOOL replacing = s_capture_replaces;
    RbxChord replaced = s_capture_replaced;
    s_capture_replaces = FALSE;

    int conflict = 0;
    WCHAR message[220];
    if (rbx_key_add(action, text, &conflict)) {
        /* The old chord goes only now, with the new one already in place: a
         * replacement that failed halfway would otherwise leave the function
         * with one key fewer than it started with. */
        if (replacing) {
            WCHAR old_text[64];
            if (rbx_key_chord_text(replaced, old_text, RBX_ARRAYSIZE(old_text)))
                rbx_key_remove(action, old_text);
        }
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls now runs %ls.", text, info.label);
    } else if (replacing && chord.vk == replaced.vk && chord.mods == replaced.mods) {
        /* Replacing a chord with itself is not a conflict, it is a no-op. */
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls left as it was.", text);
    } else if (conflict) {
        RbxKeyActionInfo other;
        if (rbx_key_action_info(conflict, &other))
            StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls already runs %ls in this window.", text,
                             other.label);
        else
            StringCchCopyW(message, RBX_ARRAYSIZE(message), L"That chord is already taken here.");
    } else if (rbx_key_binding_count(action) >= RBX_KEY_MAX_BINDINGS) {
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls already has %d keys, which is the most.",
                         info.label, RBX_KEY_MAX_BINDINGS);
    } else if (chord.mods & RBX_KMOD_WIN) {
        StringCchCopyW(message, RBX_ARRAYSIZE(message),
                       L"Win+ belongs to the system window alone - the shell takes it first.");
    } else {
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls could not be added.", text);
    }

    settings_fill(hwnd);
    settings_say(hwnd, message);
}

/* The function row: add a key, take them all away, or go back to the default. */
static void settings_key_row_command(HWND hwnd, int action, UINT vk)
{
    RbxKeyActionInfo info;
    if (!rbx_key_action_info(action, &info))
        return;

    WCHAR message[220];
    WCHAR keys[160];

    if (vk == VK_RETURN) {
        s_capture_action = action;
        s_capture_replaces = FALSE;
        settings_fill(hwnd);
        settings_describe(hwnd);
        return;
    }

    if (vk == VK_DELETE) {
        if (rbx_key_binding_count(action) == 0) {
            settings_say(hwnd, L"That function has no key to take away.");
            return;
        }
        rbx_key_clear(action);
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls has no key now.", info.label);
        settings_fill(hwnd);
        settings_say(hwnd, message);
        return;
    }

    if (vk == 'R') {
        rbx_key_reset(action);
        rbx_key_bindings_text(action, keys, RBX_ARRAYSIZE(keys));
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls back to its default: %ls", info.label, keys);
        settings_fill(hwnd);
        settings_say(hwnd, message);
    }
}

/* A chord row: this one, by name. */
static void settings_chord_row_command(HWND hwnd, int action, int index, UINT vk)
{
    RbxKeyActionInfo info;
    RbxChord chord;
    WCHAR text[64];
    if (!rbx_key_action_info(action, &info) || !rbx_key_binding_chord(action, index, &chord) ||
        !rbx_key_chord_text(chord, text, RBX_ARRAYSIZE(text)))
        return;

    WCHAR message[220];

    if (vk == VK_DELETE) {
        rbx_key_remove(action, text);
        WCHAR keys[160];
        rbx_key_bindings_text(action, keys, RBX_ARRAYSIZE(keys));
        StringCchPrintfW(message, RBX_ARRAYSIZE(message), L"%ls dropped.  %ls now: %ls", text, info.label, keys);
        settings_fill(hwnd);
        settings_say(hwnd, message);
        return;
    }

    if (vk == VK_RETURN) {
        s_capture_action = action;
        s_capture_replaces = TRUE;
        s_capture_replaced = chord;
        settings_fill(hwnd);
        settings_describe(hwnd);
    }
}

/* Every key the list answers, in one place, because the list is a child control
 * and the keys would otherwise never reach the window. */
static BOOL settings_list_key(HWND parent, UINT vk)
{
    BOOL ctrl = (GetKeyState(VK_CONTROL) < 0);
    BOOL alt = (GetKeyState(VK_MENU) < 0);

    if (s_capture_action) {
        settings_capture_chord(parent, vk);
        return TRUE;
    }


    if (alt)
        return FALSE; /* Alt+arrows move the window; the list wants none of it */

    if (vk == VK_ESCAPE || (ctrl && vk == 'W')) {
        PostMessageW(parent, WM_CLOSE, 0, 0);
        return TRUE;
    }

    if ((ctrl && vk == 'F') || (!ctrl && vk == VK_OEM_2)) {
        HWND filter = GetDlgItem(parent, RBX_SETTINGS_FILTER_ID);
        if (filter) {
            SetFocus(filter);
            SendMessageW(filter, EM_SETSEL, 0, -1);
        }
        return TRUE;
    }

    RbxSettingsRow row;
    if (!settings_selected_row(parent, &row))
        return FALSE;

    switch (row.kind) {
    case RBX_ROW_OPTION:
        if (vk == VK_RETURN || vk == VK_SPACE) {
            settings_toggle_option(parent, row.number);
            return TRUE;
        }
        break;
    case RBX_ROW_FONT:
        if (vk == VK_RETURN || vk == VK_SPACE) {
            if (settings_choose_font(parent, row.number)) {
                settings_fill(parent);
                settings_describe(parent);
            }
            return TRUE;
        }
        break;
    case RBX_ROW_VALUE:
        if (vk == VK_LEFT || vk == VK_RIGHT) {
            settings_step_value(parent, row.number, (vk == VK_RIGHT) ? 1 : -1);
            return TRUE;
        }
        break;
    case RBX_ROW_KEY:
        if (vk == VK_RETURN || vk == VK_DELETE || vk == 'R') {
            settings_key_row_command(parent, row.number, vk);
            return TRUE;
        }
        break;
    case RBX_ROW_CHORD:
        if (vk == VK_RETURN || vk == VK_DELETE) {
            settings_chord_row_command(parent, row.number, row.index, vk);
            return TRUE;
        }
        break;
    case RBX_ROW_CLOCK:
        if (settings_clock_row_command(parent, row.number, vk))
            return TRUE;
        break;
    case RBX_ROW_COLOR:
        if (settings_color_row_command(parent, row.number, vk))
            return TRUE;
        break;
    case RBX_ROW_SCHEME:
        if (vk == 'R') {
            rbx_config_set_scheme(RBX_SCHEME_INANIS);
            settings_fill(parent);
            settings_say(parent, L"Color scheme: inanis");
            return TRUE;
        }
        if (vk == VK_RETURN || vk == VK_SPACE || vk == VK_LEFT || vk == VK_RIGHT) {
            int next = (rbx_g_color_scheme_kind == RBX_SCHEME_PLAIN) ? RBX_SCHEME_INANIS : RBX_SCHEME_PLAIN;
            rbx_config_set_scheme(next);
            settings_fill(parent);
            settings_say(parent, (next == RBX_SCHEME_PLAIN) ? L"Color scheme: plain" : L"Color scheme: inanis");
            return TRUE;
        }
        break;
    default:
        break;
    }
    return FALSE;
}

/* ------------------------------------------------------------ the window */

/* Text size, opacity, move and resize: the four every document window here
 * answers, in the shape rbx_clip.c and the command box use. */
static BOOL settings_adjust_message(HWND wnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    if (!wnd)
        return FALSE;

    if (msg == WM_MOUSEWHEEL) {
        BOOL ctrl = (LOWORD(w_param) & MK_CONTROL) || (GetKeyState(VK_CONTROL) < 0);
        BOOL alt = (GetKeyState(VK_MENU) < 0);
        int delta = ((short)HIWORD(w_param) > 0) ? 1 : -1;

        if (alt) {
            if (rbx_step_alpha_value(&s_settings_alpha, delta)) {
                SetLayeredWindowAttributes(wnd, 0, s_settings_alpha, LWA_ALPHA);
                settings_write_int(L"alpha", (int)s_settings_alpha);
            }
            return TRUE;
        }
        if (ctrl) {
            double ws = rbx_window_scale(wnd);
            int size = (int)(ABS(rbx_g_commandbox_font_size) / (ws > 0 ? ws : 1.0) + 0.5);
            size += delta;
            if (size < 8)
                size = 8;
            if (size > 72)
                size = 72;
            rbx_g_commandbox_font_size = -SCW(ws, size);
            save_commandbox_font_config();
            settings_apply_font(wnd);
            RECT rc;
            GetClientRect(wnd, &rc);
            settings_layout(wnd, rc.right, rc.bottom);
            return TRUE;
        }
        return FALSE;
    }

    if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN)
        return FALSE;

    BOOL is_ctrl = (GetKeyState(VK_CONTROL) < 0);
    BOOL is_alt = (GetKeyState(VK_MENU) < 0) || (msg == WM_SYSKEYDOWN);
    if (!is_alt)
        return FALSE; /* Ctrl+arrows belong to the rows here, not to the frame */
    (void)is_ctrl;

    int step = SCW(rbx_window_scale(wnd), 20);
    int dx = 0, dy = 0;
    if (w_param == VK_LEFT)
        dx = -step;
    else if (w_param == VK_RIGHT)
        dx = step;
    else if (w_param == VK_UP)
        dy = -step;
    else if (w_param == VK_DOWN)
        dy = step;

    if (dx || dy) {
        move_window_by_offset(wnd, dx, dy);
        return TRUE;
    }
    (void)l_param;
    return FALSE;
}

/* WASD is the arrows here, as it is in the taskbox: a hand that has learned to
 * walk that grid without leaving the home row should not have to move for this
 * window. Only bare - Ctrl+W closes, and Alt+A is the window moving left. */
static UINT settings_navigation_key(UINT vk)
{
    if ((GetKeyState(VK_CONTROL) < 0) || (GetKeyState(VK_MENU) < 0))
        return vk;

    switch (vk) {
    case 'W':
        return VK_UP;
    case 'S':
        return VK_DOWN;
    case 'A':
        return VK_LEFT;
    case 'D':
        return VK_RIGHT;
    default:
        return vk;
    }
}

/* Which row the pointer is over, kept current so the drawing can invert it. */
static void settings_track_hover(HWND list, LPARAM l_param)
{
    POINT pt = {GET_X_LPARAM(l_param), GET_Y_LPARAM(l_param)};
    DWORD hit = (DWORD)SendMessageW(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
    int count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
    int row = (HIWORD(hit) || (int)LOWORD(hit) >= count) ? -1 : (int)LOWORD(hit);

    if (row != s_hover_row) {
        s_hover_row = row;
        InvalidateRect(list, NULL, FALSE);
    }

    TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, list, 0};
    TrackMouseEvent(&tme);
}

static LRESULT CALLBACK settings_filter_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param,
                                                      UINT_PTR subclass_id, DWORD_PTR ref_data)
{
    (void)subclass_id;
    (void)ref_data;
    HWND parent = GetParent(hwnd);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS)
        InvalidateRect(parent, NULL, TRUE); /* the field's line follows the focus */
    if (msg == WM_KEYDOWN) {
        if ((GetKeyState(VK_CONTROL) < 0) && w_param == 'W') {
            PostMessageW(parent, WM_CLOSE, 0, 0);
            return 0;
        }
        if (w_param == VK_ESCAPE) {
            if (GetWindowTextLengthW(hwnd) > 0) {
                SetWindowTextW(hwnd, L"");
            } else {
                HWND list = GetDlgItem(parent, RBX_SETTINGS_LIST_ID);
                if (list)
                    SetFocus(list);
            }
            return 0;
        }
        if (w_param == VK_DOWN || w_param == VK_RETURN) {
            HWND list = GetDlgItem(parent, RBX_SETTINGS_LIST_ID);
            if (list) {
                SetFocus(list);
                if (SendMessageW(list, LB_GETCURSEL, 0, 0) < 0 && SendMessageW(list, LB_GETCOUNT, 0, 0) > 0)
                    SendMessageW(list, LB_SETCURSEL, 0, 0);
                settings_describe(parent);
            }
            return 0;
        }
    }
    if (msg == WM_CHAR && (w_param == L'\r' || w_param == L'\n' || w_param == 0x1B))
        return 0;
    return DefSubclassProc(hwnd, msg, w_param, l_param);
}

static LRESULT CALLBACK settings_list_subclass_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param,
                                                    UINT_PTR subclass_id, DWORD_PTR ref_data)
{
    (void)subclass_id;
    (void)ref_data;

    HWND parent = GetParent(hwnd);

    /* Not while a chord is being captured: there the raw key is the answer, and
     * refusing it is settings_capture_chord's job rather than this one's. */
    if (!s_capture_action && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN))
        w_param = settings_navigation_key((UINT)w_param);

    /* While a chord is being captured this control answers nothing else - not
     * the wheel, not Alt+arrows - because anything it did answer would be a
     * chord that cannot be bound. */
    if (!s_capture_action && settings_adjust_message(parent, msg, w_param, l_param))
        return 0;

    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) {
        if (settings_list_key(parent, (UINT)w_param))
            return 0;
    }

    /* A listbox jumps to the row whose text starts with the letter typed. Here
     * the letters are commands ('R' restores a default) and the rows all start
     * with spaces, so the search would do nothing but eat them. */
    if (msg == WM_CHAR)
        return 0;

    if (msg == WM_MOUSEMOVE)
        settings_track_hover(hwnd, l_param);
    if (msg == WM_MOUSELEAVE && s_hover_row != -1) {
        s_hover_row = -1;
        InvalidateRect(hwnd, NULL, FALSE);
    }

    /* A double click is what a mouse says instead of Enter: the same row, the
     * same act. Without it the font rows could only be reached from the
     * keyboard, which would make the chooser a keyboard feature by accident. */
    if (msg == WM_LBUTTONDBLCLK) {
        RbxSettingsRow row;
        if (settings_selected_row(parent, &row)) {
            if (row.kind == RBX_ROW_FONT) {
                if (settings_choose_font(parent, row.number)) {
                    settings_fill(parent);
                    settings_describe(parent);
                }
                return 0;
            }
            if (row.kind == RBX_ROW_OPTION) {
                settings_toggle_option(parent, row.number);
                return 0;
            }
            if (row.kind == RBX_ROW_CLOCK) {
                settings_clock_row_command(parent, row.number, VK_RETURN);
                return 0;
            }
            if (row.kind == RBX_ROW_COLOR) {
                settings_color_row_command(parent, row.number, VK_RETURN);
                return 0;
            }
            if (row.kind == RBX_ROW_SCHEME) {
                int next = (rbx_g_color_scheme_kind == RBX_SCHEME_PLAIN) ? RBX_SCHEME_INANIS : RBX_SCHEME_PLAIN;
                rbx_config_set_scheme(next);
                settings_fill(parent);
                settings_say(parent, (next == RBX_SCHEME_PLAIN) ? L"Color scheme: plain" : L"Color scheme: inanis");
                return 0;
            }
            if (row.kind == RBX_ROW_KEY || row.kind == RBX_ROW_CHORD) {
                if (row.kind == RBX_ROW_KEY)
                    settings_key_row_command(parent, row.number, VK_RETURN);
                else
                    settings_chord_row_command(parent, row.number, row.index, VK_RETURN);
                return 0;
            }
        }
    }

    LRESULT result = DefSubclassProc(hwnd, msg, w_param, l_param);
    if (msg == WM_KEYDOWN || msg == WM_LBUTTONUP)
        settings_describe(parent);
    return result;
}

LRESULT CALLBACK settings_wnd_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param)
{
    switch (msg) {
    case WM_CREATE: {
        rbx_apply_dwm_attributes_document(hwnd);
        HINSTANCE instance = GetModuleHandleW(NULL);

        HWND filter = CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_LEFT | ES_AUTOHSCROLL,
                                      0, 0, 0, 0, hwnd, (HMENU)RBX_SETTINGS_FILTER_ID, instance, NULL);
        if (filter) {
            SendMessageW(filter, EM_SETCUEBANNER, TRUE, (LPARAM)L"Filter settings... (Ctrl+F)");
            SetWindowSubclass(filter, settings_filter_subclass_proc, 3, 0);
        }

        CreateWindowExW(0, L"LISTBOX", NULL,
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_HASSTRINGS |
                            LBS_OWNERDRAWVARIABLE,
                        0, 0, 0, 0, hwnd, (HMENU)RBX_SETTINGS_LIST_ID, instance, NULL);
        /* SS_CENTERIMAGE: a one-line static keeps its text in the middle of
         * the line, which grows with the font (R1.24). */
        CreateWindowExW(0, L"STATIC", NULL, WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_CENTERIMAGE, 0, 0, 0, 0, hwnd,
                        (HMENU)RBX_SETTINGS_STATUS_ID, instance, NULL);

        /* Hidden until a format row asks for it. Single line, so no line break
         * can be typed or pasted into it, and limited to the longest format. */
        CreateWindowExW(0, L"EDIT", NULL, WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd,
                        (HMENU)RBX_SETTINGS_EDIT_ID, instance, NULL);
        HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
        if (edit) {
            SendMessageW(edit, EM_SETLIMITTEXT, (WPARAM)RBX_TIMEFMT_MAX_FORMAT, 0);
            SetWindowSubclass(edit, settings_edit_subclass_proc, 2, 0);
        }

        HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
        if (list)
            SetWindowSubclass(list, settings_list_subclass_proc, 1, 0);

        settings_apply_font(hwnd);
        settings_fill(hwnd);
        if (list) {
            SendMessageW(list, LB_SETCURSEL, 1, 0); /* the first row that is not a heading */
            SetFocus(list);
        }
        settings_describe(hwnd);
        return 0;
    }

    case WM_SIZE:
        settings_layout(hwnd, LOWORD(l_param), HIWORD(l_param));
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT *mis = (MEASUREITEMSTRUCT *)l_param;
        if (mis && mis->CtlID == RBX_SETTINGS_LIST_ID) {
            mis->itemHeight = (UINT)settings_item_height_for(hwnd, s_measuring_kind, s_measuring_kind == RBX_ROW_HEADING);
        }
        return TRUE;
    }

    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)l_param;
        if (!dis || dis->CtlID != RBX_SETTINGS_LIST_ID || (int)dis->itemID < 0)
            break;

        int lb_index = (int)dis->itemID;
        int r_idx = (int)dis->itemData;
        int kind = (r_idx >= 0 && r_idx < s_row_count) ? s_rows[r_idx].kind : RBX_ROW_HEADING;
        int number = (r_idx >= 0 && r_idx < s_row_count) ? s_rows[r_idx].number : 0;
        BOOL actionable = settings_row_is_actionable(kind);
        BOOL focused = (dis->itemState & ODS_SELECTED) ? TRUE : FALSE;
        BOOL hovered = (lb_index == s_hover_row) && actionable;

        const RbxUiPalette *dpal = rbx_ui_doc_palette();
        RbxDocumentColors page = rbx_document_colors();
        COLORREF bg = page.bg;
        COLORREF fg = page.text;
        if (focused) {
            bg = rbx_ui_doc_select_color();
            if (rbx_g_is_high_contrast)
                fg = GetSysColor(COLOR_HIGHLIGHTTEXT);
        } else if (hovered) {
            bg = dpal->bg2;
        }

        HBRUSH brush = rbx_cached_solid_brush(bg);
        if (brush)
            FillRect(dis->hDC, &dis->rcItem, brush);

        if (kind == RBX_ROW_SPACER)
            return TRUE;

        double ws = rbx_window_scale(hwnd);
        if (focused) {
            int bw = SCW(ws, 3);
            if (bw < 2)
                bw = 2;
            RECT bar = {dis->rcItem.left, dis->rcItem.top, dis->rcItem.left + bw, dis->rcItem.bottom};
            HBRUSH acc = rbx_cached_solid_brush(dpal->accent);
            if (acc)
                FillRect(dis->hDC, &bar, acc);
        }

        WCHAR text[512];
        text[0] = L'\0';
        int len = (int)SendMessageW(dis->hwndItem, LB_GETTEXTLEN, (WPARAM)lb_index, 0);
        if (len > 0 && len < (int)RBX_ARRAYSIZE(text))
            SendMessageW(dis->hwndItem, LB_GETTEXT, (WPARAM)lb_index, (LPARAM)text);

        BOOL major_heading = (kind == RBX_ROW_HEADING && text[0] != L'\0' && text[0] != L' ');
        if (major_heading) {
            RECT rule = {dis->rcItem.left, dis->rcItem.top + SCW(ws, 3), dis->rcItem.right,
                         dis->rcItem.top + SCW(ws, 3) + 1};
            HBRUSH hbr_rule = rbx_cached_solid_brush(dpal->line);
            if (hbr_rule)
                FillRect(dis->hDC, &rule, hbr_rule);
        }

        HFONT font = (major_heading && s_row_font) ? s_row_font : rbx_g_commandbox_font;
        HFONT old_font = font ? (HFONT)SelectObject(dis->hDC, font) : NULL;
        SetBkMode(dis->hDC, TRANSPARENT);
        COLORREF text_fg = major_heading ? dpal->accent : ((kind == RBX_ROW_HEADING) ? dpal->muted : fg);
        SetTextColor(dis->hDC, text_fg);

        RECT text_rc = dis->rcItem;
        text_rc.left += SCW(ws, 6);
        if (major_heading)
            text_rc.top += SCW(ws, 5);
        DrawTextW(dis->hDC, text, -1, &text_rc, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);

        BOOL blink_row = (kind == RBX_ROW_CLOCK && number == RBX_CLOCK_ROW_BLINK_COLOR);
        if (blink_row || kind == RBX_ROW_COLOR) {
            int inset = (dis->rcItem.bottom - dis->rcItem.top) / 5;
            int side = (dis->rcItem.bottom - dis->rcItem.top) - inset * 2;
            RECT swatch = {dis->rcItem.left + SCW(ws, 6), dis->rcItem.top + inset,
                           dis->rcItem.left + SCW(ws, 6) + side, dis->rcItem.bottom - inset};
            HBRUSH swatch_brush =
                rbx_cached_solid_brush(blink_row ? rbx_clock_blink_color() : settings_color_row_effective(number));
            if (swatch_brush && side > 0) {
                FillRect(dis->hDC, &swatch, swatch_brush);
                HBRUSH swatch_line = rbx_cached_solid_brush(dpal->line_strong);
                if (swatch_line)
                    FrameRect(dis->hDC, &swatch, swatch_line);
            }
        }

        if (old_font)
            SelectObject(dis->hDC, old_font);
        return TRUE;
    }

    case WM_SETFOCUS: {
        HWND list = GetDlgItem(hwnd, RBX_SETTINGS_LIST_ID);
        HWND edit = GetDlgItem(hwnd, RBX_SETTINGS_EDIT_ID);
        if (s_edit_which >= 0 && edit)
            SetFocus(edit);
        else if (list)
            SetFocus(list);
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(w_param) == RBX_SETTINGS_FILTER_ID && HIWORD(w_param) == EN_CHANGE) {
            if (s_edit_which >= 0)
                settings_edit_cancel(hwnd);
            settings_fill(hwnd);
            return 0;
        }
        if (LOWORD(w_param) == RBX_SETTINGS_EDIT_ID && HIWORD(w_param) == EN_CHANGE && s_edit_which >= 0)
            settings_edit_report(hwnd);
        return 0;

    case WM_ACTIVATE:
        /* Whatever changed while this window was away - a wheel over the
         * toolbar, a menu item, a command line - is what it should be showing.
         * It is a view, so it re-reads rather than remembers. */
        if (LOWORD(w_param) != WA_INACTIVE)
            settings_fill(hwnd);
        return 0;

    case WM_MOUSEWHEEL:
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (settings_adjust_message(hwnd, msg, w_param, l_param))
            return 0;
        if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && settings_list_key(hwnd, (UINT)w_param))
            return 0;
        break;

    case WM_ERASEBKGND: {
        rbx_document_paint_background(hwnd, (HDC)w_param);
        const RbxUiPalette *dpal = rbx_ui_doc_palette();
        HBRUSH fill = rbx_cached_solid_brush(rbx_document_field_colors().bg);
        const struct {
            const RECT *field;
            int id;
        } fields[] = {{&s_settings_filter_field, RBX_SETTINGS_FILTER_ID}, {&s_settings_edit_field, RBX_SETTINGS_EDIT_ID}};
        for (int i = 0; i < (int)RBX_ARRAYSIZE(fields); ++i) {
            HWND child = GetDlgItem(hwnd, fields[i].id);
            if (!child || IsRectEmpty(fields[i].field) || !IsWindowVisible(child))
                continue;
            if (fill)
                FillRect((HDC)w_param, fields[i].field, fill);
            HBRUSH line = rbx_cached_solid_brush((GetFocus() == child) ? dpal->accent2 : dpal->line_strong);
            if (line)
                FrameRect((HDC)w_param, fields[i].field, line);
        }
        return 1;
    }

    case WM_SETTINGCHANGE:
        /* Light and dark can change while the window is open, and every colour
         * here is read at paint time, so a repaint is the whole of it. */
        if (should_refresh_theme_on_setting_change(l_param)) {
            update_theme_colors();
            rbx_apply_dwm_attributes_document(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;

    case WM_CTLCOLOREDIT:
        return rbx_on_ctlcolor_field((HDC)w_param);

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX: {
        /* The same two-tone the command box has: the list is the page, and the
         * line beneath it takes the field colour its input box uses, so the
         * part that talks back is told apart the same way in both windows. */
        HWND child = (HWND)l_param;
        int cid = child ? GetDlgCtrlID(child) : 0;
        if (cid == RBX_SETTINGS_STATUS_ID || cid == RBX_SETTINGS_FILTER_ID || cid == RBX_SETTINGS_EDIT_ID)
            return rbx_on_ctlcolor_field((HDC)w_param);
        return rbx_on_ctlcolor_document((HDC)w_param);
    }

    case WM_DPICHANGED:
        rbx_apply_dpi_suggested_rect(hwnd, l_param);
        settings_apply_font(hwnd);
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        s_capture_action = 0;
        s_capture_replaces = FALSE;
        s_edit_which = -1;
        s_settings_wnd = NULL;
        settings_release_row_font();
        s_hover_row = -1;
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, w_param, l_param);
}

void rbx_settings_toggle_window(void)
{
    if (s_settings_wnd && IsWindow(s_settings_wnd)) {
        if (IsWindowVisible(s_settings_wnd) && !IsIconic(s_settings_wnd) &&
            GetForegroundWindow() == s_settings_wnd) {
            ShowWindow(s_settings_wnd, SW_HIDE);
            return;
        }
        settings_fill(s_settings_wnd);
        ShowWindow(s_settings_wnd, IsIconic(s_settings_wnd) ? SW_RESTORE : SW_SHOWNORMAL);
        rbx_force_foreground(s_settings_wnd);
        return;
    }

    POINT pt = {0, 0};
    GetCursorPos(&pt);
    double ws = rbx_point_scale(pt);

    s_settings_wnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED, RBX_CLASS_SETTINGS, L"Settings",
                                     WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                         WS_THICKFRAME | WS_CLIPCHILDREN,
                                     pt.x, pt.y, SCW(ws, 620), SCW(ws, 520), NULL, NULL,
                                     GetModuleHandleW(NULL), NULL);
    if (!s_settings_wnd)
        return;

    settings_load_view();
    SetLayeredWindowAttributes(s_settings_wnd, 0, s_settings_alpha, LWA_ALPHA);
    ensure_window_visible(s_settings_wnd, NULL);
    ShowWindow(s_settings_wnd, SW_SHOWNORMAL);
    rbx_force_foreground(s_settings_wnd);
}
