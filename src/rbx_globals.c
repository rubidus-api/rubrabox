#include "rbx_common.h"

color_scheme_t rbx_g_custom_palette = {RBX_THEME_CUSTOM_BG, RBX_THEME_CUSTOM_BORDER, RBX_THEME_CUSTOM_TEXT,
                                      RBX_THEME_CUSTOM_FLASH, RBX_THEME_CUSTOM_SELECTED};
COLORREF rbx_g_color_focus_bg = RBX_COLOR_FOCUS_BG_DEFAULT;
COLORREF rbx_g_color_stat_cpu = RBX_COLOR_STAT_CPU_DEFAULT;
COLORREF rbx_g_color_stat_mem = RBX_COLOR_STAT_MEM_DEFAULT;
COLORREF rbx_g_color_stat_bat = RBX_COLOR_STAT_BAT_DEFAULT;
COLORREF rbx_g_color_stat_temp = RBX_COLOR_STAT_TEMP_DEFAULT;
COLORREF rbx_g_color_stat_gpu = RBX_COLOR_STAT_GPU_DEFAULT;
COLORREF rbx_g_color_clock_blink = RBX_COLOR_CLOCK_BLINK_DEFAULT;
COLORREF rbx_g_color_value_alpha_lo = RBX_COLOR_VALUE_ALPHA_LO_DEFAULT;
COLORREF rbx_g_color_value_alpha_hi = RBX_COLOR_VALUE_ALPHA_HI_DEFAULT;
COLORREF rbx_g_color_value_bright_lo = RBX_COLOR_VALUE_BRIGHT_LO_DEFAULT;
COLORREF rbx_g_color_value_bright_hi = RBX_COLOR_VALUE_BRIGHT_HI_DEFAULT;
COLORREF rbx_g_color_value_vol_lo = RBX_COLOR_VALUE_VOL_LO_DEFAULT;
COLORREF rbx_g_color_value_vol_hi = RBX_COLOR_VALUE_VOL_HI_DEFAULT;
int rbx_g_color_scheme_kind = RBX_SCHEME_INANIS;
color_scheme_t rbx_g_color_scheme_dark = {0};
color_scheme_t rbx_g_color_scheme_light = {0};
color_scheme_t rbx_g_color_scheme_selected = {0};
int rbx_g_is_dark_mode = 1;
BOOL rbx_g_is_high_contrast = FALSE;
COLORREF rbx_g_system_accent_color = 0;
BOOL rbx_g_has_system_accent_color = FALSE;

double rbx_g_scale_factor = 1.0;

HWND rbx_g_toolbar_wnd = NULL;
HWND rbx_g_edit_msg_wnd = NULL;
HWND rbx_g_tooltip_wnd = NULL;
BOOL rbx_g_toolbar_tips_suppressed = FALSE;
HWND rbx_g_taskbox_wnd = NULL;
HWND rbx_g_commandbox_wnd = NULL;
HWND rbx_g_commandbox_out_wnd = NULL;
HWND rbx_g_commandbox_in_wnd = NULL;
HWND rbx_g_commandbox_btn_wnd = NULL;
HFONT rbx_g_commandbox_font = NULL;
int rbx_g_commandbox_font_size = -16;
BYTE rbx_g_commandbox_alpha = 204;
WCHAR rbx_g_commandbox_font_name[LF_FACESIZE] = {0};
HMENU rbx_g_h_audio_submenu = NULL;

UINT rbx_g_shellhook_msg = 0;
HWND rbx_g_floater_wnd = NULL;
HWND rbx_g_about_wnd = NULL;
HWND rbx_g_prev_active_hwnd = NULL;
HFONT rbx_g_main_font = NULL;
HFONT rbx_g_floater_time_font = NULL;
HFONT rbx_g_floater_date_font = NULL;
HFONT rbx_g_toolbar_btn_font = NULL;
HFONT rbx_g_toolbar_badge_font = NULL;
unsigned rbx_g_font_generation = 0;
HBRUSH rbx_g_main_bg_brush = NULL;
int rbx_g_floater_font_size = 28;
int rbx_g_current_font_size = -22;
int rbx_g_edit_font_size = -16;
BYTE rbx_g_floater_alpha = 204;
BYTE rbx_g_taskbox_alpha = 204;
int rbx_g_floater_highlight_ticks = 0;
int rbx_g_taskbox_highlight_ticks = 0;
BOOL rbx_g_hotkey_registered = FALSE;
WCHAR rbx_g_pending_command_line[RBX_MAX_PATH] = {0};
BOOL rbx_g_has_pending_command_line = FALSE;

WCHAR rbx_g_base_path[RBX_MAX_PATH] = {0};
WCHAR rbx_g_shortcuts_path[RBX_MAX_PATH] = {0};
WCHAR rbx_g_config_path[RBX_MAX_PATH] = {0};
WCHAR rbx_g_font_name[64] = L"Segoe UI";
WCHAR rbx_g_doc_font_name[64] = L"Segoe UI";

ShortcutItem rbx_g_shortcuts[RBX_MAX_SHORTCUTS] = {0};
int rbx_g_shortcut_count = 0;
ShortcutItem rbx_g_folders[RBX_MAX_SHORTCUTS];
int rbx_g_folder_count = 0;

AudioDevice rbx_g_audio_devices[RBX_MAX_AUDIO_DEVICES] = {0};
int rbx_g_audio_device_count = 0;

WindowItem rbx_g_window_items[RBX_MAX_WINDOW_ITEMS] = {0};
WindowItem rbx_g_new_items[RBX_MAX_WINDOW_ITEMS] = {0};
int rbx_g_window_count = 0;

BOOL rbx_g_in_sizemove = FALSE;

/* Pointer/menu interaction states */
POINT rbx_g_last_mouse_pos = {-1, -1};
BOOL rbx_g_keyboard_mode = FALSE;
BOOL rbx_g_badge_mod_peek = FALSE;
BOOL rbx_g_taskbox_filter_on = FALSE;
WCHAR rbx_g_taskbox_filter[RBX_TASKBOX_FILTER_CCH];
BOOL rbx_g_status_is_welcome = FALSE;
BOOL rbx_g_hover_check_armed = TRUE;
BOOL rbx_g_floater_show_stats = TRUE;
RECT rbx_g_floater_home_rect = {0, 0, 0, 0};
RECT rbx_g_taskbox_expand_rect = {0, 0, 0, 0};
BOOL rbx_g_floater_home_valid = FALSE;
BOOL rbx_g_taskbox_pinned = FALSE;
BOOL rbx_g_taskbox_open_on_hover = FALSE;
BOOL rbx_g_taskbox_group_rows = FALSE;
BOOL rbx_g_window_outline = TRUE;
BOOL rbx_g_tabbox_on_hover = TRUE;
ULONGLONG rbx_g_edit_msg_tick = 0;
RbxRelocateDirection rbx_g_relocate_direction = RBX_RELOCATE_NORTH;
BOOL rbx_g_menu_active = FALSE;
POINT rbx_g_drag_start_pt = {0, 0};

MonitorInfo rbx_g_monitors[RBX_MAX_MONITORS] = {0};
int rbx_g_monitor_count = 0;
