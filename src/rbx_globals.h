#ifndef RBX_GLOBALS_H
#define RBX_GLOBALS_H

/* Global state variables declared extern */
extern color_scheme_t rbx_g_custom_palette; /* configurable via [colors] */
extern COLORREF rbx_g_color_focus_bg;
extern COLORREF rbx_g_color_stat_cpu;
extern COLORREF rbx_g_color_stat_mem;
extern COLORREF rbx_g_color_stat_bat;
extern COLORREF rbx_g_color_stat_temp;
extern COLORREF rbx_g_color_stat_gpu;
extern COLORREF rbx_g_color_clock_blink; /* [colors] clock_blink */
extern COLORREF rbx_g_color_value_alpha_lo;
extern COLORREF rbx_g_color_value_alpha_hi;
extern COLORREF rbx_g_color_value_bright_lo;
extern COLORREF rbx_g_color_value_bright_hi;
extern COLORREF rbx_g_color_value_vol_lo;
extern COLORREF rbx_g_color_value_vol_hi;
extern int rbx_g_color_scheme_kind; /* RBX_SCHEME_INANIS or RBX_SCHEME_PLAIN */
extern color_scheme_t rbx_g_color_scheme_dark;
extern color_scheme_t rbx_g_color_scheme_light;
extern color_scheme_t rbx_g_color_scheme_selected;
extern int rbx_g_is_dark_mode;
extern BOOL rbx_g_is_high_contrast;
extern COLORREF rbx_g_system_accent_color;
extern BOOL rbx_g_has_system_accent_color;

extern double rbx_g_scale_factor;

extern HWND rbx_g_toolbar_wnd;
extern HWND rbx_g_edit_msg_wnd;
extern HWND rbx_g_tooltip_wnd;
/* TRUE while a box (tabs, Dir, Set, Opt) is open: the row's tooltip stays
 * off, because the button that opened the box pops its tip right over it and a
 * tooltip under the pointer takes the wheel and the click meant for the box. */
extern BOOL rbx_g_toolbar_tips_suppressed;
extern HWND rbx_g_taskbox_wnd;
extern HWND rbx_g_commandbox_wnd;
extern HWND rbx_g_commandbox_out_wnd;
extern HWND rbx_g_commandbox_in_wnd;
extern HWND rbx_g_commandbox_btn_wnd;
extern HFONT rbx_g_commandbox_font;
extern int rbx_g_commandbox_font_size;
extern BYTE rbx_g_commandbox_alpha;
extern WCHAR rbx_g_commandbox_font_name[LF_FACESIZE];
extern HMENU rbx_g_h_audio_submenu;

extern UINT rbx_g_shellhook_msg;
extern HWND rbx_g_floater_wnd;
extern HWND rbx_g_about_wnd;
extern HWND rbx_g_prev_active_hwnd;
extern HFONT rbx_g_main_font;
extern HFONT rbx_g_floater_time_font;
extern HFONT rbx_g_floater_date_font;
extern HFONT rbx_g_toolbar_btn_font;
extern HFONT rbx_g_toolbar_badge_font;
/* Ticks on every release_font_handle; see the note there. */
extern unsigned rbx_g_font_generation;
extern HBRUSH rbx_g_main_bg_brush;
extern int rbx_g_floater_font_size;
extern int rbx_g_current_font_size;
extern int rbx_g_edit_font_size;
extern BYTE rbx_g_floater_alpha;
extern BYTE rbx_g_taskbox_alpha;
extern int rbx_g_floater_highlight_ticks;
extern int rbx_g_taskbox_highlight_ticks;
extern BOOL rbx_g_hotkey_registered;
extern WCHAR rbx_g_pending_command_line[RBX_MAX_PATH];
extern BOOL rbx_g_has_pending_command_line;

extern WCHAR rbx_g_base_path[RBX_MAX_PATH];
extern WCHAR rbx_g_shortcuts_path[RBX_MAX_PATH];
extern WCHAR rbx_g_config_path[RBX_MAX_PATH];
extern WCHAR rbx_g_font_name[64];
/* Notes and clipboard entries are text a reader writes and reads at length,
 * which is a different job from labelling a button, so they get a family of
 * their own rather than borrowing the UI's. Empty means "whatever the UI uses",
 * which is what it was before this existed. */
extern WCHAR rbx_g_doc_font_name[64];

extern ShortcutItem rbx_g_shortcuts[RBX_MAX_SHORTCUTS];
extern int rbx_g_shortcut_count;
/* Shortcuts that point at a folder rather than a program. They are not icons in
 * the grid - a folder is a place to go, not a thing to run, and a dozen of them
 * crowd out the programs - so they are collected here and reached through the
 * Dir button instead. Same file, same folder, same .lnk: only the destination
 * decides which of the two lists a shortcut lands in. */
extern ShortcutItem rbx_g_folders[RBX_MAX_SHORTCUTS];
extern int rbx_g_folder_count;

extern AudioDevice rbx_g_audio_devices[RBX_MAX_AUDIO_DEVICES];
extern int rbx_g_audio_device_count;

extern WindowItem rbx_g_window_items[RBX_MAX_WINDOW_ITEMS];
extern WindowItem rbx_g_new_items[RBX_MAX_WINDOW_ITEMS];
extern int rbx_g_window_count;

extern BOOL rbx_g_in_sizemove;

/* Pointer/menu interaction states */
extern POINT rbx_g_last_mouse_pos;
/* TRUE while the taskbox is being driven by the keyboard. See
 * rbx_keyboard_mode_begin in rbx_taskbox.h for what it changes and why. */
extern BOOL rbx_g_keyboard_mode;
extern BOOL rbx_g_badge_mod_peek; /* TRUE while Shift/Ctrl/Alt is held in Taskbox (D-U1) */
/* The taskbox filter (R1.23): on from `/` or Ctrl+F until Esc, a run or a hide;
 * the query is what has been typed since. */
#define RBX_TASKBOX_FILTER_CCH 64
extern BOOL rbx_g_taskbox_filter_on;
extern WCHAR rbx_g_taskbox_filter[RBX_TASKBOX_FILTER_CCH];
extern BOOL rbx_g_hover_check_armed;
extern BOOL rbx_g_floater_show_stats; /* [floater] show_stats: battery/CPU/memory line */
extern RECT rbx_g_floater_home_rect;   /* floater position before a click/hotkey expand */
extern RECT rbx_g_taskbox_expand_rect; /* taskbox position right after that expand */
extern BOOL rbx_g_floater_home_valid;
extern BOOL rbx_g_taskbox_pinned;      /* P button: taskbox stays open, no hover auto-collapse */
extern BOOL rbx_g_taskbox_group_rows;    /* [taskbox] rows_by_group: windows, shortcuts and buttons each start a row */
/* Set at initial taskbox creation and cleared as soon as append_message() or
 * the idle status clock updates the status line (D-U9 / Phase 1). */
extern BOOL rbx_g_status_is_welcome;

extern BOOL rbx_g_taskbox_open_on_hover; /* [taskbox] open_on_hover: pointer opens it, not just a click */
extern BOOL rbx_g_window_outline;        /* [taskbox] window_outline: a task icon outlines its window */
extern BOOL rbx_g_tabbox_on_hover;       /* [taskbox] tab_box: a tabbed icon opens its list of tabs */
extern ULONGLONG rbx_g_edit_msg_tick;  /* tick of the last status-line message */
extern RbxRelocateDirection rbx_g_relocate_direction; /* heading the M click is walking */
extern BOOL rbx_g_menu_active;
extern POINT rbx_g_drag_start_pt;

extern MonitorInfo rbx_g_monitors[RBX_MAX_MONITORS];
extern int rbx_g_monitor_count;

#endif /* RBX_GLOBALS_H */
