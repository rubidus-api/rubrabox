/* The floater clock's settings - see rbx_clock.h.
 *
 * A format is text somebody typed, or text somebody wrote into the settings
 * file by hand, and it ends up deciding what is drawn every second. So there is
 * one way in: rbx_clock_set_format for a new value, clock_read_format for the
 * file, and both go through rbx_timefmt_validate before the value is kept. It is
 * never passed to a printf-style function as the format argument, here or
 * anywhere else. */
#include "rbx_clock.h"
#include "rbx_globals.h"
#include "rbx_utils.h"
#include "rbx_config.h"
#include "rbx_options.h"
#include "widgets/rbx_floater.h"

static const WCHAR *const clock_default_formats[RBX_CLOCK_FORMAT_COUNT] = {L"%H:%M", L"%a, %b %-d"};
static const WCHAR *const clock_format_keys[RBX_CLOCK_FORMAT_COUNT] = {L"time_format", L"date_format"};
static const WCHAR *const clock_format_labels[RBX_CLOCK_FORMAT_COUNT] = {L"Clock format", L"Date format"};

static WCHAR s_formats[RBX_CLOCK_FORMAT_COUNT][RBX_TIMEFMT_MAX_FORMAT + 1] = {L"%H:%M", L"%a, %b %-d"};
static RbxHoverMode s_hover_region = RBX_HOVER_MINUTES; /* which part, when hover is on at all */
static BOOL s_blink = FALSE;
static int s_names = RBX_TIMEFMT_NAMES_ENGLISH;
static const WCHAR *const clock_names_words[RBX_TIMEFMT_NAMES_COUNT] = {L"english", L"korean"};

static BOOL clock_valid_which(int which)
{
    return which >= 0 && which < RBX_CLOCK_FORMAT_COUNT;
}

const WCHAR *rbx_clock_format(int which)
{
    return clock_valid_which(which) ? s_formats[which] : L"";
}

const WCHAR *rbx_clock_default_format(int which)
{
    return clock_valid_which(which) ? clock_default_formats[which] : L"";
}

const WCHAR *rbx_clock_format_label(int which)
{
    return clock_valid_which(which) ? clock_format_labels[which] : L"";
}

/* The format as the file holds it, or FALSE when the key is missing, was cut
 * short by the read, carries a bad escape, or does not validate. */
static BOOL clock_read_format(int which, WCHAR *out, size_t out_cch)
{
    /* Room for the longest stored form and then some, so a value that fills the
     * buffer is known to be longer than anything this program wrote. */
    WCHAR stored[RBX_TIMEFMT_STORED_CCH + 8];
    DWORD got = GetPrivateProfileStringW(L"floater", clock_format_keys[which], L"", stored,
                                         (DWORD)RBX_ARRAYSIZE(stored), rbx_g_config_path);
    if (got == 0 || got >= RBX_ARRAYSIZE(stored) - 1)
        return FALSE;

    WCHAR format[RBX_TIMEFMT_MAX_FORMAT + 1];
    if (rbx_timefmt_unescape(format, (int)RBX_ARRAYSIZE(format), stored) < 0)
        return FALSE;
    if (rbx_timefmt_validate(format, NULL) != RBX_TIMEFMT_OK)
        return FALSE;
    return SUCCEEDED(StringCchCopyW(out, out_cch, format));
}

static BOOL clock_write_format(int which, const WCHAR *format)
{
    WCHAR stored[RBX_TIMEFMT_STORED_CCH];
    if (rbx_timefmt_escape(stored, (int)RBX_ARRAYSIZE(stored), format) < 0)
        return FALSE;

    /* Quoted: the profile API hands back what is between the quotes, spaces at
     * either end included, where an unquoted value would come back trimmed. */
    WCHAR quoted[RBX_TIMEFMT_STORED_CCH + 2];
    if (FAILED(StringCchPrintfW(quoted, RBX_ARRAYSIZE(quoted), L"\"%ls\"", stored)))
        return FALSE;
    return WritePrivateProfileStringW(L"floater", clock_format_keys[which], quoted, rbx_g_config_path) != 0;
}

static void clock_changed(void)
{
    rbx_floater_clock_changed();
}

int rbx_clock_set_format(int which, const WCHAR *format, int *err_pos)
{
    if (err_pos)
        *err_pos = 0;
    if (!clock_valid_which(which))
        return RBX_TIMEFMT_EMPTY;

    RbxTimefmtError error = rbx_timefmt_validate(format, err_pos);
    if (error != RBX_TIMEFMT_OK)
        return (int)error;

    /* Written first and read back, so what the running program shows is what
     * the next start will show. If the file does not return the same text, the
     * old value goes back in and nothing changes. */
    WCHAR kept[RBX_TIMEFMT_MAX_FORMAT + 1];
    if (!clock_write_format(which, format) || !clock_read_format(which, kept, RBX_ARRAYSIZE(kept)) ||
        wcscmp(kept, format) != 0) {
        clock_write_format(which, s_formats[which]);
        return RBX_CLOCK_SET_NOT_KEPT;
    }

    StringCchCopyW(s_formats[which], RBX_ARRAYSIZE(s_formats[which]), format);
    clock_changed();
    return RBX_CLOCK_SET_OK;
}

static void clock_parts(const SYSTEMTIME *st, RbxTimeParts *parts)
{
    parts->year = st->wYear;
    parts->month = st->wMonth;
    parts->day = st->wDay;
    parts->wday = st->wDayOfWeek;
    parts->hour = st->wHour;
    parts->minute = st->wMinute;
    parts->second = st->wSecond;
    parts->names = s_names;
}

void rbx_clock_render(int which, const SYSTEMTIME *st, WCHAR *out, int cch, RbxTimeSpans *spans)
{
    if (spans) {
        spans->hour_start = spans->hour_end = -1;
        spans->minute_start = spans->minute_end = -1;
    }
    if (!out || cch <= 0)
        return;
    out[0] = L'\0';
    if (!st || !clock_valid_which(which))
        return;

    RbxTimeParts parts;
    clock_parts(st, &parts);
    if (rbx_timefmt_format(out, cch, s_formats[which], &parts, spans) > 0)
        return;
    /* The stored format was validated on its way in, so this is not expected;
     * a clock that shows the default is still a clock. */
    rbx_timefmt_format(out, cch, clock_default_formats[which], &parts, spans);
}

BOOL rbx_clock_preview(const WCHAR *format, WCHAR *out, int cch)
{
    if (!out || cch <= 0)
        return FALSE;
    out[0] = L'\0';

    SYSTEMTIME st;
    GetLocalTime(&st);
    RbxTimeParts parts;
    clock_parts(&st, &parts);
    return rbx_timefmt_format(out, cch, format, &parts, NULL) > 0;
}

/* ------------------------------------------------------------ names */

int rbx_clock_names(void)
{
    return s_names;
}

const WCHAR *rbx_clock_names_text(int names)
{
    return (names >= 0 && names < RBX_TIMEFMT_NAMES_COUNT) ? clock_names_words[names] : L"";
}

void rbx_clock_set_names(int names)
{
    if (names < 0 || names >= RBX_TIMEFMT_NAMES_COUNT)
        return;
    s_names = names;
    WritePrivateProfileStringW(L"floater", L"names", clock_names_words[names], rbx_g_config_path);
    clock_changed();
}

/* ------------------------------------------------------------ hover */

static const WCHAR *const clock_region_names[RBX_HOVER_MODE_COUNT] = {L"", L"minutes", L"hours", L"both"};

RbxHoverMode rbx_clock_hover_mode(void)
{
    return rbx_g_taskbox_open_on_hover ? s_hover_region : RBX_HOVER_CLICK_ONLY;
}

const WCHAR *rbx_clock_hover_mode_text(RbxHoverMode mode)
{
    switch (mode) {
    case RBX_HOVER_CLICK_ONLY:
        return L"click only";
    case RBX_HOVER_MINUTES:
        return L"hover on the minutes";
    case RBX_HOVER_HOURS:
        return L"hover on the hours";
    case RBX_HOVER_BOTH:
        return L"hover on hours or minutes";
    default:
        return L"";
    }
}

void rbx_clock_set_hover_mode(RbxHoverMode mode)
{
    if (mode < RBX_HOVER_CLICK_ONLY || mode >= RBX_HOVER_MODE_COUNT)
        return;

    /* On or off is the existing switch - the O menu and `write option
     * hoveropen` set the same one - and the region is remembered across a turn
     * through click only. */
    int option = rbx_option_find(L"hoveropen");
    if (mode != RBX_HOVER_CLICK_ONLY) {
        s_hover_region = mode;
        WritePrivateProfileStringW(L"taskbox", L"hover_region", clock_region_names[mode], rbx_g_config_path);
    }
    if (option)
        rbx_option_set(option, mode != RBX_HOVER_CLICK_ONLY, NULL);
}

/* ------------------------------------------------------------ blink */

BOOL rbx_clock_blink(void)
{
    return s_blink;
}

void rbx_clock_set_blink(BOOL on)
{
    s_blink = on ? TRUE : FALSE;
    WritePrivateProfileStringW(L"floater", L"blink", s_blink ? L"1" : L"0", rbx_g_config_path);
    clock_changed();
}

COLORREF rbx_clock_blink_color(void)
{
    return rbx_g_color_clock_blink;
}

void rbx_clock_set_blink_color(COLORREF color)
{
    rbx_g_color_clock_blink = color & 0x00FFFFFFu;
    rbx_config_save_color(L"clock_blink", rbx_g_color_clock_blink);
    clock_changed();
}

void rbx_clock_reset_blink_color(void)
{
    rbx_clock_set_blink_color(RBX_COLOR_CLOCK_BLINK_DEFAULT);
}

/* ------------------------------------------------------------ file */

void rbx_clock_load_config(void)
{
    for (int which = 0; which < RBX_CLOCK_FORMAT_COUNT; ++which) {
        if (!clock_read_format(which, s_formats[which], RBX_ARRAYSIZE(s_formats[which])))
            StringCchCopyW(s_formats[which], RBX_ARRAYSIZE(s_formats[which]), clock_default_formats[which]);
        /* Written back either way, like every other key: a file that never held
         * the key gains it, and one that held something unusable is repaired. */
        clock_write_format(which, s_formats[which]);
    }

    WCHAR region[16];
    GetPrivateProfileStringW(L"taskbox", L"hover_region", L"minutes", region, (DWORD)RBX_ARRAYSIZE(region),
                             rbx_g_config_path);
    s_hover_region = RBX_HOVER_MINUTES;
    for (int mode = RBX_HOVER_MINUTES; mode < RBX_HOVER_MODE_COUNT; ++mode) {
        if (_wcsicmp(region, clock_region_names[mode]) == 0)
            s_hover_region = (RbxHoverMode)mode;
    }
    WritePrivateProfileStringW(L"taskbox", L"hover_region", clock_region_names[s_hover_region], rbx_g_config_path);

    WCHAR names[16];
    GetPrivateProfileStringW(L"floater", L"names", clock_names_words[RBX_TIMEFMT_NAMES_ENGLISH], names,
                             (DWORD)RBX_ARRAYSIZE(names), rbx_g_config_path);
    s_names = RBX_TIMEFMT_NAMES_ENGLISH;
    for (int i = 0; i < RBX_TIMEFMT_NAMES_COUNT; ++i) {
        if (_wcsicmp(names, clock_names_words[i]) == 0)
            s_names = i;
    }
    WritePrivateProfileStringW(L"floater", L"names", clock_names_words[s_names], rbx_g_config_path);

    s_blink = (GetPrivateProfileIntW(L"floater", L"blink", 0, rbx_g_config_path) != 0);
    WritePrivateProfileStringW(L"floater", L"blink", s_blink ? L"1" : L"0", rbx_g_config_path);
}

void rbx_clock_reset_all(void)
{
    for (int which = 0; which < RBX_CLOCK_FORMAT_COUNT; ++which) {
        StringCchCopyW(s_formats[which], RBX_ARRAYSIZE(s_formats[which]), clock_default_formats[which]);
        clock_write_format(which, s_formats[which]);
    }
    s_hover_region = RBX_HOVER_MINUTES;
    WritePrivateProfileStringW(L"taskbox", L"hover_region", clock_region_names[s_hover_region], rbx_g_config_path);
    s_names = RBX_TIMEFMT_NAMES_ENGLISH;
    WritePrivateProfileStringW(L"floater", L"names", clock_names_words[s_names], rbx_g_config_path);
    s_blink = FALSE;
    WritePrivateProfileStringW(L"floater", L"blink", L"0", rbx_g_config_path);
    clock_changed();
}
