#ifndef RBX_CLOCK_H
#define RBX_CLOCK_H

#include "rbx_common.h"
#include "rbx_timefmt.h"

/* What the floater's clock shows and how it answers the pointer: the two
 * formats, the half-second colour change, and which part of the clock opens the
 * taskbox on hover. The floater draws; this owns the settings, checks every
 * value on its way in - from the settings window and from the file alike - and
 * writes what it accepted. */

enum {
    RBX_CLOCK_FORMAT_TIME = 0, /* the large line */
    RBX_CLOCK_FORMAT_DATE = 1, /* the line under it */
    RBX_CLOCK_FORMAT_COUNT
};

/* How the taskbox opens from the floater. A click opens it in every mode; the
 * three hover modes add the pointer resting on that part of the clock. */
typedef enum RbxHoverMode {
    RBX_HOVER_CLICK_ONLY = 0,
    RBX_HOVER_MINUTES,
    RBX_HOVER_HOURS,
    RBX_HOVER_BOTH,
    RBX_HOVER_MODE_COUNT
} RbxHoverMode;

/* Reads [floater] time_format, date_format, names, blink and [taskbox] hover_region.
 * A value that is missing, too long, or not a valid format is replaced by its
 * default, in memory and in the file. */
void rbx_clock_load_config(void);
/* Everything back to its default, written. Part of Reset All. */
void rbx_clock_reset_all(void);

const WCHAR *rbx_clock_format(int which);
const WCHAR *rbx_clock_default_format(int which);
const WCHAR *rbx_clock_format_label(int which);

/* The result of asking for a new format. */
#define RBX_CLOCK_SET_OK 0
#define RBX_CLOCK_SET_NOT_KEPT (-1) /* valid, but the settings file did not hand it back unchanged */
/* Validates `format`, and only then applies and saves it. Returns
 * RBX_CLOCK_SET_OK, RBX_CLOCK_SET_NOT_KEPT, or the RbxTimefmtError (positive) with
 * the offending offset in err_pos. Anything but OK leaves the format as it was. */
int rbx_clock_set_format(int which, const WCHAR *format, int *err_pos);

/* The line as it reads at `st`. Always leaves a terminated string in `out`: if
 * the stored format somehow fails, the default is rendered in its place. */
void rbx_clock_render(int which, const SYSTEMTIME *st, WCHAR *out, int cch, RbxTimeSpans *spans);
/* The same for a format that is not the stored one - the settings window's
 * preview. FALSE, and an empty string, when it is not valid. */
BOOL rbx_clock_preview(const WCHAR *format, WCHAR *out, int cch);

RbxHoverMode rbx_clock_hover_mode(void);
void rbx_clock_set_hover_mode(RbxHoverMode mode);
const WCHAR *rbx_clock_hover_mode_text(RbxHoverMode mode);

BOOL rbx_clock_blink(void);
void rbx_clock_set_blink(BOOL on);
/* The language of the day and month names: RBX_TIMEFMT_NAMES_*. */
int rbx_clock_names(void);
void rbx_clock_set_names(int names);
const WCHAR *rbx_clock_names_text(int names);

COLORREF rbx_clock_blink_color(void);
void rbx_clock_set_blink_color(COLORREF color);
void rbx_clock_reset_blink_color(void);

#endif /* RBX_CLOCK_H */
