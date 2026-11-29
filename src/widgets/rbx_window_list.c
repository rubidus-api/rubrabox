/* Alt-tab window list refresh and Explorer path resolution. */
#include "rbx_taskbox_internal.h"
#include "../rbx_utils.h"
#include "../rbx_config.h"
#include "../rbx_globals.h"
#include "../rbx_tabs.h"

static BOOL get_explorer_path(IShellWindows *psw, HWND target_hwnd, WCHAR *out_path, int max_len)
{
    if (!psw || !out_path || max_len <= 0)
        return FALSE;
    out_path[0] = L'\0';

    long count = 0;
    if (FAILED(psw->lpVtbl->get_Count(psw, &count))) {
        return FALSE;
    }

    BOOL found = FALSE;
    for (long i = 0; i < count; i++) {
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_I4;
        v.lVal = i;
        IDispatch *pdisp = NULL;
        if (SUCCEEDED(psw->lpVtbl->Item(psw, v, &pdisp)) && pdisp) {
            IWebBrowser2 *pwb = NULL;
            if (SUCCEEDED(pdisp->lpVtbl->QueryInterface(pdisp, &IID_IWebBrowser2, (void **)&pwb)) && pwb) {
                /* Try reading hw as long or INT_PTR depending on headers. SHANDLE_PTR is standard */
                LONG_PTR hw = 0;
                if (SUCCEEDED(pwb->lpVtbl->get_HWND(pwb, &hw)) && (HWND)hw == target_hwnd) {
                    BSTR url = NULL;
                    if (SUCCEEDED(pwb->lpVtbl->get_LocationURL(pwb, &url)) && url) {
                        DWORD pc_len = (DWORD)max_len;
                        if (SUCCEEDED(PathCreateFromUrlW(url, out_path, &pc_len, 0))) {
                            found = TRUE;
                        } else {
                            /* Might be search-ms: or other specialized protocol; fallback */
                            BSTR title = NULL;
                            if (SUCCEEDED(pwb->lpVtbl->get_LocationName(pwb, &title)) && title) {
                                lstrcpynW(out_path, title, max_len);
                                release_bstr(&title);
                            } else {
                                lstrcpynW(out_path, url, max_len);
                            }
                            found = TRUE;
                        }
                        release_bstr(&url);
                    }
                }
                RBX_RELEASE_COM(pwb);
            }
            RBX_RELEASE_COM(pdisp);
        }
        if (found)
            break;
    }
    return found;
}

/* One IShellWindows instance per refresh pass; creating it per Explorer window
 * made every one-second refresh quadratic in COM traffic. */
static IShellWindows *refresh_acquire_shell_windows(IShellWindows **psw)
{
    if (!*psw) {
        if (FAILED(CoCreateInstance(&CLSID_ShellWindows, NULL, CLSCTX_ALL, &IID_IShellWindows, (void **)psw))) {
            *psw = NULL;
        }
    }
    return *psw;
}

/* The resolved path is remembered per window: the IShellWindows walk above is
 * cross-process COM per collection entry, and it used to run once per Explorer
 * window per second. The answer only changes when the user navigates, and
 * navigating renames the window - so the raw title, already in hand for free,
 * is the revalidation key. A failure is remembered the same way: a window
 * whose path cannot be resolved will not resolve any better one second later,
 * only after it changes. */
#define RBX_EXPLORER_CACHE 32
static BOOL explorer_path_for(IShellWindows **shell_windows, HWND hwnd, const WCHAR *raw_title, WCHAR *out,
                              int out_cch)
{
    typedef struct ExplorerPathEntry {
        HWND hwnd;
        BOOL resolved;
        WCHAR title[RBX_MAX_STR];
        WCHAR path[RBX_MAX_PATH];
    } ExplorerPathEntry;
    static ExplorerPathEntry s_cache[RBX_EXPLORER_CACHE];
    static int s_next = 0;

    for (int i = 0; i < RBX_EXPLORER_CACHE; ++i) {
        if (s_cache[i].hwnd == hwnd && lstrcmpW(s_cache[i].title, raw_title) == 0) {
            if (s_cache[i].resolved)
                StringCchCopyW(out, (size_t)out_cch, s_cache[i].path);
            return s_cache[i].resolved;
        }
    }

    ExplorerPathEntry *slot = NULL;
    for (int i = 0; i < RBX_EXPLORER_CACHE; ++i) {
        if (s_cache[i].hwnd == NULL || s_cache[i].hwnd == hwnd || !IsWindow(s_cache[i].hwnd)) {
            slot = &s_cache[i];
            break;
        }
    }
    if (!slot) {
        slot = &s_cache[s_next];
        s_next = (s_next + 1) % RBX_EXPLORER_CACHE;
    }

    slot->hwnd = hwnd;
    StringCchCopyW(slot->title, RBX_ARRAYSIZE(slot->title), raw_title);
    slot->resolved =
        get_explorer_path(refresh_acquire_shell_windows(shell_windows), hwnd, slot->path, RBX_MAX_PATH);
    if (slot->resolved)
        StringCchCopyW(out, (size_t)out_cch, slot->path);
    return slot->resolved;
}

/* Tabs no longer fan out into the grid. They live in the hover sub-box
 * instead - one window is one icon, orderable like any other, and the tab
 * list is read when somebody looks at it rather than on a background clock.
 * See docs/rfc/RFC-2026-07-tabs-as-task-icons.md, D8; the reading machinery is
 * rbx_tabs.c and the presentation is widgets/rbx_tabbox.c. */

void refresh_window_list(BOOL force)
{
    int new_count = 0;
    IShellWindows *shell_windows = NULL; /* acquired lazily, once per pass */
    ZeroMemory(rbx_g_new_items, sizeof(rbx_g_new_items));

    /* 1단계: 기존 창 유효성 체크 및 아이콘 재사용 */
    for (int i = 0; i < rbx_g_window_count; i++) {
        if (new_count >= RBX_MAX_WINDOW_ITEMS) {
            /* No room left: the remaining old items are dropped, and each may
             * still own its icon. Breaking here would leak them. */
            release_window_item_icon(&rbx_g_window_items[i]);
            continue;
        }

        /* One entry per window; a duplicate can only be a leftover. */
        BOOL already_added = FALSE;
        for (int j = 0; j < new_count; ++j) {
            if (rbx_g_new_items[j].hwnd == rbx_g_window_items[i].hwnd) {
                already_added = TRUE;
                break;
            }
        }
        if (already_added) {
            release_window_item_icon(&rbx_g_window_items[i]);
            continue;
        }

        if (IsWindow(rbx_g_window_items[i].hwnd) && is_alt_tab_window(rbx_g_window_items[i].hwnd)) {
            rbx_g_new_items[new_count] = (WindowItem){0};
            rbx_g_new_items[new_count].hwnd = rbx_g_window_items[i].hwnd;
            BOOL retry_now = TRUE;
            if (!force && !rbx_g_window_items[i].icon && rbx_g_window_items[i].icon_retry_wait > 0) {
                /* Still waiting out the backoff from earlier failures. */
                rbx_g_new_items[new_count].icon_misses = rbx_g_window_items[i].icon_misses;
                rbx_g_new_items[new_count].icon_retry_wait = rbx_g_window_items[i].icon_retry_wait - 1;
                retry_now = FALSE;
            }
            if (retry_now && (force || !rbx_g_window_items[i].icon)) {
                /* A window asked for its icon while it was still starting up can
                 * answer nothing, and the old code kept that nothing for the life
                 * of the window. Asking again stops a permanently blank cell -
                 * but each ask blocks on the target window and reads disk, so a
                 * window that keeps failing earns a growing pause: 3 quick
                 * retries, then doubling waits capped near half a minute. */
                release_window_item_icon(&rbx_g_window_items[i]);
                rbx_g_new_items[new_count].icon = get_window_icon(rbx_g_window_items[i].hwnd, ABS(rbx_g_current_font_size),
                                                                 &rbx_g_new_items[new_count].own_icon);
                if (rbx_g_new_items[new_count].icon) {
                    rbx_g_new_items[new_count].icon_misses = 0;
                    rbx_g_new_items[new_count].icon_retry_wait = 0;
                } else {
                    int misses = rbx_g_window_items[i].icon_misses + 1;
                    rbx_g_new_items[new_count].icon_misses = misses;
                    if (misses > 3) {
                        int wait = 1 << ((misses - 3 < 5) ? (misses - 3) : 5);
                        rbx_g_new_items[new_count].icon_retry_wait = wait;
                    }
                }
            } else if (!retry_now) {
                /* keep nothing this pass; the fields above already carried over */
            } else {
                rbx_g_new_items[new_count].icon = rbx_g_window_items[i].icon;
                rbx_g_new_items[new_count].own_icon = rbx_g_window_items[i].own_icon;
                rbx_g_window_items[i].icon = NULL;
                rbx_g_window_items[i].own_icon = FALSE;
            }

            rbx_g_new_items[new_count].exists = TRUE;
            StringCchCopyW(rbx_g_new_items[new_count].process_name, RBX_MAX_STR, rbx_g_window_items[i].process_name);
            rbx_g_new_items[new_count].process_id = rbx_g_window_items[i].process_id;

            if (GetWindowTextW(rbx_g_new_items[new_count].hwnd, rbx_g_new_items[new_count].title, RBX_MAX_STR) == 0) {
                rbx_g_new_items[new_count].title[0] = L'\0';
            }

            if (lstrcmpiW(rbx_g_new_items[new_count].process_name, L"explorer.exe") == 0) {
                static WCHAR path[RBX_MAX_PATH];
                if (explorer_path_for(&shell_windows, rbx_g_new_items[new_count].hwnd,
                                      rbx_g_new_items[new_count].title, path, RBX_MAX_PATH)) {
                    StringCchCopyW(rbx_g_new_items[new_count].title, RBX_MAX_STR, path);
                }
            }

            new_count++;
        } else {
            release_window_item_icon(&rbx_g_window_items[i]);
        }
    }

    /* 2단계: 새로 나타난 창 추가 */
    HWND hwnd = GetTopWindow(NULL);
    while (hwnd) {
        if (is_alt_tab_window(hwnd)) {
            BOOL exists = FALSE;
            for (int i = 0; i < new_count; i++) {
                if (rbx_g_new_items[i].hwnd == hwnd) {
                    exists = TRUE;
                    break;
                }
            }

            if (!exists) {
                if (new_count >= RBX_MAX_WINDOW_ITEMS)
                    break;

                rbx_g_new_items[new_count] = (WindowItem){0};
                rbx_g_new_items[new_count].hwnd = hwnd;
                rbx_g_new_items[new_count].icon =
                    get_window_icon(hwnd, ABS(rbx_g_current_font_size), &rbx_g_new_items[new_count].own_icon);
                rbx_g_new_items[new_count].exists = TRUE;
                get_process_name_by_hwnd(hwnd, rbx_g_new_items[new_count].process_name, RBX_MAX_STR,
                                         &rbx_g_new_items[new_count].process_id);

                if (GetWindowTextW(hwnd, rbx_g_new_items[new_count].title, RBX_MAX_STR) == 0) {
                    rbx_g_new_items[new_count].title[0] = L'\0';
                }

                if (lstrcmpiW(rbx_g_new_items[new_count].process_name, L"explorer.exe") == 0) {
                    static WCHAR path[RBX_MAX_PATH];
                    if (explorer_path_for(&shell_windows, hwnd, rbx_g_new_items[new_count].title, path,
                                          RBX_MAX_PATH)) {
                        StringCchCopyW(rbx_g_new_items[new_count].title, RBX_MAX_STR, path);
                    }
                }

                new_count++;
            }
        }
        hwnd = GetWindow(hwnd, GW_HWNDNEXT);
    }

    RBX_RELEASE_COM(shell_windows);


    BOOL changed = force || (new_count != rbx_g_window_count);
    if (!changed) {
        for (int i = 0; i < rbx_g_window_count; i++) {
            if (rbx_g_new_items[i].hwnd != rbx_g_window_items[i].hwnd ||
                rbx_g_new_items[i].tab_index != rbx_g_window_items[i].tab_index ||
                lstrcmpW(rbx_g_new_items[i].title, rbx_g_window_items[i].title) != 0) {
                changed = TRUE;
                break;
            }
        }
    }

    rbx_g_window_count = new_count;
    for (int i = 0; i < rbx_g_window_count; i++) {
        rbx_g_window_items[i] = rbx_g_new_items[i];
    }

    if (changed && rbx_g_taskbox_wnd) {
        update_layout(rbx_g_taskbox_wnd);
        if (rbx_g_toolbar_wnd)
            InvalidateRect(rbx_g_toolbar_wnd, NULL, FALSE);
    }
}

