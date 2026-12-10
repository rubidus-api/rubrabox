#ifndef RBX_UTILS_H
#define RBX_UTILS_H

#include "rbx_common.h"

/* Manual GUID definitions for Core Audio to avoid including initguid.h which clashes with uuid.lib */
extern const GUID CLSID_MMDeviceEnumerator;
extern const GUID IID_IMMDeviceEnumerator;
extern const GUID IID_IAudioEndpointVolume;

/* Utility Functions */
int get_system_brightness(void);
void set_system_brightness(int brightness);
void restore_system_gamma(void);
int get_system_volume(void);
void set_system_volume(int percent);
int get_system_mute(void);
void set_system_mute(int mute);
void rbx_reset_audio_endpoint_cache(void);
void rbx_refresh_brightness_cache(void);
void update_audio_device_list(void);
BOOL set_default_audio_device(const WCHAR *device_id);
void init_color_scheme(void);
void update_theme_colors(void);
void apply_dwm_attributes(HWND hwnd);
void rbx_apply_class_background(HWND hwnd);
void rbx_update_scale_from_dpi(UINT dpi);
void rbx_apply_dpi_suggested_rect(HWND hwnd, LPARAM l_param);
void rbx_force_foreground(HWND hwnd);
void rbx_expand_taskbox_from_floater(HWND floater_wnd, HWND taskbox_wnd);
BOOL rbx_relocate_taskbox_away(HWND taskbox_wnd);
double rbx_window_scale(HWND hwnd);
double rbx_point_scale(POINT pt);

/* Per-monitor Windows display-scale (DPI) control. The supported percentages a
 * monitor exposes are a contiguous window; rbx_display_scale_options() reports
 * that window and the current value so a menu can check and disable entries. */
#define RBX_SCALE_OPTION_COUNT 6
typedef struct RbxDisplayScale {
    BOOL valid;            /* the query succeeded */
    int current_percent;   /* 0 when the current value is unknown */
    int min_percent;       /* lowest percentage this monitor allows */
    int max_percent;       /* highest percentage this monitor allows */
    WCHAR name[128];       /* friendly monitor name, or its GDI device name */
} RbxDisplayScale;

/* The fixed set offered in the menu, in order. */
extern const int rbx_display_scale_options[RBX_SCALE_OPTION_COUNT];

BOOL rbx_query_display_scale(HMONITOR monitor, RbxDisplayScale *out);
BOOL rbx_set_display_scale(HMONITOR monitor, int percent);

/* How the displays are arranged - the four states Win+P offers, which are the
 * only four Windows has: one screen, the same picture on both, one desk across
 * both, the other screen.
 *
 * Named the way Windows names them rather than "display 1" and "display 2",
 * because the call is not numbered: it speaks of the internal panel and the
 * external one. On a laptop those are 1 and 2; on a desktop Windows decides
 * which is which. A row promising to pick a particular monitor would be
 * promising something this cannot do. */
enum {
    RBX_TOPOLOGY_INTERNAL = 0, /* PC screen only */
    RBX_TOPOLOGY_CLONE,        /* Duplicate: the same picture on both */
    RBX_TOPOLOGY_EXTEND,       /* Extend: one desk across both */
    RBX_TOPOLOGY_EXTERNAL,     /* Second screen only */
    RBX_TOPOLOGY_COUNT
};

const WCHAR *rbx_display_topology_label(int which);
/* Which one is in force, or -1 when Windows will not say - it answers with one
 * of these four only when the current arrangement came from its own database,
 * and a layout built by hand has no name among them. */
int rbx_display_topology_current(void);
/* Switch to one of them: the same call Win+P makes. */
BOOL rbx_display_topology_set(int which);
/* The five resolutions Mon's right-click forces (owner, 2026-11-19). */
extern const int rbx_display_resolution_options[RBX_RESOLUTION_OPTION_COUNT][2];
BOOL rbx_display_resolution_current(const WCHAR *device, int *out_w, int *out_h);
LONG rbx_display_resolution_set(const WCHAR *device, int width, int height);

/* Per-monitor backlight. DDC/CI drives the real backlight where the display
 * answers; the rest fall back to a gamma ramp on that display's own DC, so
 * dimming one monitor no longer dims the whole desktop. */
#define RBX_BRIGHTNESS_OPTION_COUNT 5
extern const int rbx_brightness_options[RBX_BRIGHTNESS_OPTION_COUNT];
BOOL rbx_query_monitor_brightness(HMONITOR monitor, int *out_percent);
/* TRUE only once a display has been probed and answered nothing at all, so a
 * menu can grey the entry instead of accepting a click that does nothing.
 * A display not yet probed is not claimed to be unavailable. */
BOOL rbx_monitor_brightness_unavailable(HMONITOR monitor);
void rbx_set_monitor_brightness(HMONITOR monitor, int percent);
void rbx_refresh_all_monitor_brightness(void);

/* The internal panel's real backlight, over WMI. It is not a DDC/CI device, so
 * none of the paths above reach it; see docs/rfc/RFC-2026-07-brightness-control.md.
 * Percentages here are already percentages - unlike DDC/CI, which speaks the
 * monitor's own scale. */
BOOL rbx_backlight_available(void);
BOOL rbx_backlight_get(int *out_percent);
BOOL rbx_backlight_set(int percent);
void rbx_backlight_shutdown(void); /* release the cached WMI connection before CoUninitialize */

/* An ACPI thermal zone in degrees Celsius, from the same root\WMI connection.
 * FALSE on the many machines whose firmware exposes no zone. It tracks CPU
 * temperature without being it; see docs/rfc/RFC-2026-07-temperature.md. */
BOOL rbx_thermal_zone_celsius(int *out_celsius);

/* Every thermal zone the machine will admit to, from both surfaces, for the
 * command box's `list sensors`. Firmware declares zones it never updates, so
 * seeing the whole list is the only way to tell a dead one from a live one. */
#define RBX_THERMAL_MAX_ZONES 16
typedef struct RbxThermalZone {
    WCHAR name[64];
    int celsius;
    BOOL from_counter; /* the performance counter rather than the WMI class */
} RbxThermalZone;
int rbx_thermal_enumerate(RbxThermalZone *out, int max);

/* HP's BIOS settings over WMI (root\HP\InstrumentedBIOS), for the Set list's
 * HP Fn Keys row; the flow around them is rbx_hpkeys.c. HRESULTs are WMI's own
 * failures; what HP's SetBIOSSetting answered comes back separately in
 * out_return (0 success, 6 access denied - a wrong or missing password). */
#define RBX_HP_VALUE_MAX 64
#define RBX_HP_VALUES_MAX 8
#define RBX_HP_PASSWORD_MAX 64
typedef struct RbxHpSetting {
    WCHAR name[RBX_HP_VALUE_MAX]; /* as the firmware spells it: what a write must use */
    WCHAR current[RBX_HP_VALUE_MAX];
    WCHAR values[RBX_HP_VALUES_MAX][RBX_HP_VALUE_MAX];
    int value_count;
    BOOL read_only;
} RbxHpSetting;
BOOL rbx_hpbios_machine_is_hp(void); /* the registry's SystemManufacturer, read once */
/* name_like is a WQL LIKE pattern; exactly one setting must match it. */
HRESULT rbx_hpbios_read(const WCHAR *name_like, RbxHpSetting *out);
HRESULT rbx_hpbios_password_is_set(BOOL *out_set);
HRESULT rbx_hpbios_write(const WCHAR *name, const WCHAR *value, const WCHAR *password, unsigned long *out_return);
/* TRUE when the display hangs off an internal connector (eDP, LVDS, or the
 * INTERNAL technology), which is what makes the WMI path the right one. */
BOOL rbx_monitor_is_internal(const WCHAR *gdi_name);

/* Menu label for a display: its number, the monitor name the driver reports
 * from EDID, and the connector it hangs off. */
void rbx_describe_monitor(const WCHAR *gdi_name, WCHAR *out, size_t out_cch);
/* The number in that label, taken from the GDI device name, so the menu and the
 * command box call the same display by the same number. */
int rbx_monitor_display_number(const WCHAR *gdi_name);

/* Window sizes offered in the task context menu and by the command box, in one
 * table so the two cannot drift apart. The menu's resize command ids are
 * consecutive, so the id offset is the index here. */
typedef struct RbxResizePreset {
    const WCHAR *name;
    int cx;
    int cy;
} RbxResizePreset;
#define RBX_RESIZE_PRESET_COUNT 12
extern const RbxResizePreset rbx_resize_presets[RBX_RESIZE_PRESET_COUNT];
/* Start with Windows: one value under the per-user Run key, holding the quoted
 * path of the running executable. */
BOOL rbx_startup_is_enabled(void);
BOOL rbx_startup_set_enabled(BOOL enabled);

void refresh_theme_surfaces(HWND hwnd);

/* Read the theme again shortly, and repaint.
 *
 * The system tells applications the theme changed before its own colours have
 * finished changing: GetSysColor answered during that window returns the values
 * on their way out, and a widget painted from them keeps a palette nobody
 * chose - a pale plate on a light desktop, which is what "the floater went
 * faint" turns out to look like. Reading once more when the dust settles costs
 * one timer and fixes it without anyone having to notice. */
void rbx_theme_settle_later(void);
BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor, LPRECT lprcMonitor, LPARAM dwData);
void update_monitor_enum(void);
HRESULT rbx_wsprintf(LPWSTR dest, size_t dest_size, LPCWSTR format, ...);
void normalize_path_for_api(const WCHAR *input, WCHAR *output, size_t output_size);
void init_paths(void);
BOOL is_alt_tab_window(HWND hwnd);

/* Task icons carry a label in their top-left corner - 0-9 then A-Z - and
 * Shift with that character activates the icon. Digits first because the first
 * ten windows are the ones reached most often and a digit is one keystroke to
 * find; 36 labels in all, after which icons simply have none. */
/* Ten windows, twenty-six shortcuts: the digits and the letters, one kind of
 * icon each. */
#define RBX_TASK_BADGE_COUNT 10
#define RBX_SHORTCUT_BADGE_COUNT 26
WCHAR rbx_task_badge_char(int index);
WCHAR rbx_shortcut_badge_char(int index);
/* That label with the modifier it needs - "S0", "SA" - for drawing. */
BOOL rbx_task_badge_text(int index, WCHAR *out, size_t out_cch);
BOOL rbx_shortcut_badge_text(int index, WCHAR *out, size_t out_cch);
int rbx_task_badge_index(WCHAR ch);
int rbx_shortcut_badge_index(WCHAR ch);
void get_process_name_by_hwnd(HWND hwnd, WCHAR *out_name, size_t out_size, DWORD *out_pid);
void get_process_path_by_hwnd(HWND hwnd, WCHAR *out_path, size_t out_size, DWORD *out_pid);
HICON get_window_icon(HWND hwnd, int size_px, BOOL *own_icon);
void release_window_item_icon(WindowItem *item);
void release_shortcut_item_icon(ShortcutItem *item);
void release_font_handle(HFONT *font, BOOL preserve_stock);
void release_brush_handle(HBRUSH *brush);
HBRUSH rbx_cached_solid_brush(COLORREF color);
HPEN rbx_cached_pen(int width, COLORREF color);
void rbx_flush_pen_cache(void);
/* Full 18-role norma_ui palette (`inanis` | `plain`, D-U6=A). Widgets invert
 * against OS theme; document windows follow OS theme directly. */
const RbxUiPalette *rbx_ui_widget_palette(void);
const RbxUiPalette *rbx_ui_doc_palette(void);
/* norma_ui colours outside the five-field scheme (see SPEC "Theme"). The
 * widget ones follow the widget scheme (inverted against Windows), the
 * document one the document colours (Windows' own theme). */
COLORREF rbx_ui_focus_color(void);     /* accent2, widgets; `focus_bg` while it is not the default */
COLORREF rbx_ui_doc_focus_color(void); /* accent2, document windows */
COLORREF rbx_ui_select_color(void);    /* select: a chosen row's fill, widgets */
COLORREF rbx_ui_honey(void);           /* honey: "this one" */
COLORREF rbx_ui_doc_select_color(void); /* select, document windows */
COLORREF rbx_ui_doc_line_strong(void);  /* line-strong, document windows: a field's or a box's edge */
/* norma_ui's box edge (N-D6): the band `rc`..`thickness` in in the faint colour
 * (`selected`), and square brackets on the four corners in line-strong, or in
 * accent2 when `focused`. */
void rbx_paint_box_frame(HDC dc, const RECT *rc, int thickness, BOOL focused);
void rbx_paint_brackets(HDC dc, const RECT *rc, COLORREF color);
int rbx_box_band(void);
void rbx_flush_solid_brush_cache(void);
void release_bstr(BSTR *value);
#define RBX_RELEASE_COM(interface_ptr)         \
    do {                                      \
        if ((interface_ptr) != NULL) {        \
            (interface_ptr)->lpVtbl->Release(interface_ptr); \
            (interface_ptr) = NULL;           \
        }                                     \
    } while (0)
#define RBX_HEAP_FREE(heap_ptr)                                \
    do {                                                      \
        if ((heap_ptr) != NULL) {                             \
            HeapFree(GetProcessHeap(), 0, (heap_ptr));        \
            (heap_ptr) = NULL;                                \
        }                                                     \
    } while (0)
#define RBX_COTASKMEM_FREE(task_ptr)       \
    do {                                  \
        if ((task_ptr) != NULL) {         \
            CoTaskMemFree(task_ptr);      \
            (task_ptr) = NULL;            \
        }                                 \
    } while (0)
typedef struct RbxPaintBuffer {
    HDC dc;
    HBITMAP bitmap;
    HBITMAP old_bitmap;
} RbxPaintBuffer;
BOOL rbx_paint_buffer_begin(HDC target_dc, int width, int height, RbxPaintBuffer *buffer);
void rbx_paint_buffer_end(RbxPaintBuffer *buffer);
int compare_shortcuts(const void *a, const void *b);
void load_shortcuts(void);
void load_shortcuts_if_changed(void);
void append_message(const WCHAR *msg);
void rbx_update_status_clock(void);
void draw_outlined_text(HDC hdc, const WCHAR *text, int len, RECT *rc, UINT format, COLORREF text_color, COLORREF outline_color);
int rbx_measure_edit_height(HWND edit_wnd, HFONT font, double scale);
int rbx_font_line_height(HWND wnd, HFONT font);
void rbx_place_field_edit(HWND edit, const RECT *inner, int line_h, int margin_x);
LRESULT rbx_on_ctlcolor_edit(HDC hdc);
typedef struct RbxDocumentColors {
    COLORREF bg;
    COLORREF text;
} RbxDocumentColors;
BOOL rbx_is_document_window(HWND hwnd);
RbxDocumentColors rbx_document_colors(void);
RbxDocumentColors rbx_document_field_colors(void);
LRESULT rbx_on_ctlcolor_document(HDC hdc);
LRESULT rbx_on_ctlcolor_field(HDC hdc);
void rbx_document_paint_background(HWND hwnd, HDC hdc);
void rbx_apply_dwm_attributes_document(HWND hwnd);

/* Pages: the document windows whose colours and opacity the reader can set
 * (owner's request, 2026-11-07, R1.4). The note editors and the note list are
 * one page. A colour never set follows the theme, and high contrast always
 * wins. RBX_DOC_PAGE_OTHER (About, the settings window) is the theme alone. */
enum {
    RBX_DOC_PAGE_OTHER = 0,
    RBX_DOC_PAGE_NOTE,
    RBX_DOC_PAGE_CLIP,
    RBX_DOC_PAGE_COMMANDBOX,
    RBX_DOC_PAGE_COUNT
};
enum { RBX_DOC_COLOR_TEXT = 0, RBX_DOC_COLOR_BG = 1 };
RbxDocumentColors rbx_document_colors_for(int page);
RbxDocumentColors rbx_document_field_colors_for(int page);
LRESULT rbx_on_ctlcolor_document_for(HDC hdc, int page);
LRESULT rbx_on_ctlcolor_field_for(HDC hdc, int page);
void rbx_document_paint_background_for(HWND hwnd, HDC hdc, int page);
void rbx_apply_dwm_attributes_document_for(HWND hwnd, int page);
const WCHAR *rbx_document_page_name(int page);
/* The colour the reader set, if any: FALSE means the page follows the theme. */
/* Exactly six hex digits, RRGGBB; anything else is FALSE. */
BOOL rbx_parse_rrggbb(const WCHAR *text, COLORREF *out);
BOOL rbx_document_page_color(int page, int which, COLORREF *out);
/* Set (or, with set FALSE, return to the theme), save, and repaint the page's
 * windows. */
void rbx_document_set_page_color(int page, int which, BOOL set, COLORREF color);
void rbx_document_pages_load(void);
/* Opacity: the note page and the clipboard. The command box keeps its own
 * (rbx_g_commandbox_alpha). Applies to every open window of the page. */
BYTE rbx_document_page_alpha(int page);
void rbx_document_set_page_alpha(int page, BYTE alpha);
/* One window of the page, as it is created. */
void rbx_document_apply_page_alpha(HWND hwnd, int page);
BOOL rbx_step_alpha_value(BYTE *alpha, int delta);
void get_toolbar_item_rect(int item_type, int item_index, int width, int height, int icon_size, RECT *out_rect);
/* The rect of one grid cell; empty for a cell outside the grid. */
void get_toolbar_cell_rect(const RbxGrid *grid, int cell_index, int icon_size, RECT *out_rect);
typedef enum RbxToolbarTextMode {
    RBX_TOOLBAR_TEXT_FOCUS = 0,
    RBX_TOOLBAR_TEXT_TOOLTIP = 1
} RbxToolbarTextMode;
typedef enum RbxToolbarClickRole {
    RBX_TOOLBAR_CLICK_NONE = 0,
    RBX_TOOLBAR_CLICK_EXIT_APP,
    RBX_TOOLBAR_CLICK_TOGGLE_DESKTOP,
    RBX_TOOLBAR_CLICK_OPEN_MENU,
    RBX_TOOLBAR_CLICK_SHOW_COMMANDBOX,
    RBX_TOOLBAR_CLICK_TOGGLE_MUTE,
    RBX_TOOLBAR_CLICK_RELOCATE_AWAY,
    RBX_TOOLBAR_CLICK_TOGGLE_PIN,
    RBX_TOOLBAR_CLICK_SHOW_NOTES,
    RBX_TOOLBAR_CLICK_SHOW_CLIPBOARD,
    RBX_TOOLBAR_CLICK_OPEN_DIRS,     /* the folder list, in the shared box */
    RBX_TOOLBAR_CLICK_OPEN_CONTROLS, /* opacity, pin, and the doors to the settings */
    RBX_TOOLBAR_CLICK_OPEN_SCALE_MENU, /* the scaling ladder for the screen this window is on */
    RBX_TOOLBAR_CLICK_RECORDER_BACKUP, /* BakREC: move the recorder's recordings to a folder */
} RbxToolbarClickRole;
typedef enum RbxToolbarDragRole {
    RBX_TOOLBAR_DRAG_NONE = 0,
    RBX_TOOLBAR_DRAG_RESIZE_TASKBOX,
    RBX_TOOLBAR_DRAG_MOVE_TASKBOX
} RbxToolbarDragRole;
const WCHAR *rbx_toolbar_builtin_label(int index);
const WCHAR *rbx_toolbar_builtin_focus_text(int index);
const WCHAR *rbx_toolbar_builtin_tooltip_text(int index);
/* That button's tooltip with the chords that reach it - "Command Box  (C,
 * Ctrl+E)". The chords are read from the key table at the moment of asking, so
 * a rebound key changes the tooltip and there is no second list to keep in step
 * with the first. FALSE when the button has no key: the plain tooltip is then
 * the whole answer. */
BOOL rbx_toolbar_builtin_tooltip_with_keys(int index, WCHAR *buffer, size_t buffer_cch);
/* The tooltip a button actually shows: the reading, then the gestures. */
BOOL rbx_toolbar_builtin_tooltip_full(int index, WCHAR *buffer, size_t buffer_cch);
/* That button's first chord as a corner badge - "CN" for Ctrl+N - or FALSE when
 * it has no chord, or none short enough to draw. */
BOOL rbx_toolbar_builtin_badge_text(int index, WCHAR *buffer, size_t buffer_cch);
BOOL rbx_toolbar_builtin_has_value(int index);
BOOL rbx_toolbar_builtin_value_text(int index, RbxToolbarTextMode mode, WCHAR *buffer, size_t buffer_cch);
/* One wheel notch on a value button. A key on the button makes the same call,
 * so the two step the same way and in the same units. FALSE when that button
 * has no value. */
BOOL rbx_toolbar_value_wheel(int index, short delta);
/* That button's reading, 0-100. FALSE when it has no value. */
BOOL rbx_toolbar_value_percent(int index, int *out);
/* Say the reading on the status line and repaint everything that shows it.
 * For a change made anywhere: the wheel, a key, the mute click, a pick from
 * the device menu. */
void rbx_toolbar_value_announce(int index);
/* The menu behind a reading button's right click: Vol the output devices, Mon
 * the screen arrangement. at_pointer places it at the pointer, otherwise at the
 * button, wherever that button is drawn. FALSE when the button has no such
 * menu. */
BOOL rbx_toolbar_builtin_context_menu(int index, BOOL at_pointer);
/* One shortcut drawn on the grid: the plate, the outline or the
 * focus ring, the program's icon, and the Shift+letter badge that reaches it
 * from anywhere in the taskbox. rc_item is the icon's square. */
void rbx_toolbar_paint_shortcut_cell(HDC dc, int s_idx, const RECT *rc_item, int icon_size, BOOL selected,
                                    BOOL hovered);
RbxToolbarClickRole rbx_toolbar_builtin_click_role(int index);
RbxToolbarDragRole rbx_toolbar_builtin_drag_role(int index);
/* The taskbox grid as it is now: the windows, the shortcuts and the row of
 * buttons. Every place that sizes,
 * paints, hit-tests or walks the grid asks these (rbx_calc.h has the rules). */
int rbx_toolbar_grid_shortcuts(void);  /* the shortcuts: every one is on the grid, once */
int rbx_toolbar_grid_item_count(void); /* everything on the grid (not the header) */
int rbx_toolbar_rows_for_cols(int cols);
int rbx_toolbar_cols_for_rows(int target_rows);
void rbx_toolbar_grid(int width, int height, int icon_size, RbxGrid *out);
/* The strip at the top of the toolbar: the status line, the whole width,
 * against the window's top edge. The grid starts under it. */
int rbx_toolbar_header_height(int icon_size);
/* The toolbar's height for that many grid rows, header included; the taskbox
 * is this plus its border top and bottom. */
int rbx_toolbar_height_for_rows(int rows, int icon_size);
/* Repaint the whole taskbox: its frame, the toolbar and the status line.
 * The taskbox has WS_CLIPCHILDREN, so invalidating it alone repaints only the
 * frame; anything that changes what the children show (a font, a colour, the
 * highlight flash) asks for this instead. */
void rbx_taskbox_invalidate(BOOL erase);
void update_toolbar_tooltips(HWND hwnd);
BOOL CALLBACK minimize_restore_enum_proc(HWND hwnd, LPARAM l_param);
void move_window_by_offset(HWND hwnd, int dx, int dy);
void resize_window_by_offset(HWND hwnd, int dw, int dh);
BOOL should_refresh_theme_on_setting_change(LPARAM l_param);
void disable_window_ime(HWND hwnd);
BOOL readonly_edit_handle_ime_messages(HWND hwnd, UINT msg, WPARAM w_param);
BOOL rbx_readonly_edit_common(HWND hwnd, UINT msg, WPARAM w_param);
BOOL rbx_get_battery_percent(int *out_percent, BOOL *out_charging);
int rbx_get_cpu_percent(void);
int rbx_get_memory_percent(void);
/* The adapter's own temperature sensor, through the same WDDM thunk Task
 * Manager reads. FALSE when no adapter reports one, which is common.
 * See docs/rfc/RFC-2026-07-temperature.md. */
BOOL rbx_get_gpu_temperature(int *out_celsius);

/* An in-memory dialog template, for the small boxes that have no entry in the
 * resource script (the HP BIOS password, the recorder backup folder). The
 * text goes after a DLGTEMPLATE's menu and class words, an item after that;
 * `atom` is the predefined class: 0x0080 button, 0x0081 edit, 0x0082 static. */
WORD *rbx_dlg_put_text(WORD *p, const WCHAR *text);
WORD *rbx_dlg_put_item(WORD *p, DWORD style, short x, short y, short cx, short cy, WORD id, WORD atom,
                      const WCHAR *text);

#endif /* RBX_UTILS_H */
