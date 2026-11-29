#ifndef RBX_KEYS_H
#define RBX_KEYS_H

#include "rbx_common.h"

/* Window - function - keys, in one table.
 *
 * Every key this program answers used to be a literal in the window procedure
 * that answered it, which meant the list of keys existed only as prose in the
 * help text, and rebinding one meant editing C. The three levels a person
 * actually thinks in are here instead:
 *
 *   context   the window the key is pressed in (the floater, the taskbox, a
 *             note...), because the same chord means different things in
 *             different windows and always has
 *   action    the function it runs, named once
 *   bindings  the chords that reach it - none, one, or several
 *
 * Zero bindings is a supported answer, not a broken row: a function reachable
 * by button and menu does not have to own a key as well.
 *
 * The file keeps one line per action under a section per context:
 *
 *   [keys.floater]
 *   command-box = C, Ctrl+E
 *   notes       = Ctrl+N
 *   clipboard   =
 *
 * A line that is absent means "the built-in default"; a line that is present
 * and empty means "no key at all". That distinction is the only reason the
 * loader looks for a sentinel rather than an empty string. */

#define RBX_KEY_MAX_BINDINGS 4

/* Modifier bits. Deliberately not MOD_* or FCONTROL: those two disagree with
 * each other, and both are about a Win32 call rather than about the chord. */
#define RBX_KMOD_CTRL 0x01u
#define RBX_KMOD_ALT 0x02u
#define RBX_KMOD_SHIFT 0x04u
#define RBX_KMOD_WIN 0x08u

enum {
    RBX_KEYCTX_SYSTEM = 1, /* registered with Windows: works with any program in front */
    RBX_KEYCTX_WIDGET,     /* the floater and the taskbox, whichever has the keyboard */
    RBX_KEYCTX_FLOATER,
    RBX_KEYCTX_TASKBOX,
    RBX_KEYCTX_COMMANDBOX,
    RBX_KEYCTX_NOTE,
    RBX_KEYCTX_CLIPBOARD,
    RBX_KEYCTX_COUNT_PLUS_ONE
};

typedef struct RbxChord {
    UINT vk;
    UINT mods; /* RBX_KMOD_* */
} RbxChord;

typedef struct RbxKeyActionInfo {
    int context;
    const WCHAR *name;  /* one word: what `bind` accepts */
    const WCHAR *label; /* what the settings window shows */
    const WCHAR *about; /* one line */
} RbxKeyActionInfo;

/* ---- the table itself */
int rbx_key_action_count(void);
BOOL rbx_key_action_info(int action, RbxKeyActionInfo *out);
/* context 0 searches every context. A unique leading prefix is enough; an
 * ambiguous one returns 0 rather than guessing. */
int rbx_key_action_find(int context, const WCHAR *name);

const WCHAR *rbx_key_context_name(int context);
const WCHAR *rbx_key_context_summary(int context);
int rbx_key_context_find(const WCHAR *name);

/* ---- bindings */
int rbx_key_binding_count(int action);
BOOL rbx_key_binding_chord(int action, int index, RbxChord *out);
/* One chord as text ("Ctrl+Shift+F1"), or every chord of an action joined by
 * commas - "-" when it has none, so a listing never has a blank column. */
BOOL rbx_key_chord_text(RbxChord chord, WCHAR *out, size_t out_cch);
BOOL rbx_key_bindings_text(int action, WCHAR *out, size_t out_cch);

BOOL rbx_key_parse_chord(const WCHAR *text, RbxChord *out);

/* A chord squeezed into the corner of an icon: "Ctrl+N" becomes "CN", "Shift+3"
 * becomes "S3". The modifiers are their initials in a fixed order - C, A, S, W -
 * so that two badges are read the same way round, and the key keeps the spelling
 * the rest of the program uses. FALSE when the key's name is too long for a
 * badge (Space, Delete, Escape): a box a reader has to squint at says less than
 * no box at all. */
BOOL rbx_key_chord_badge(RbxChord chord, WCHAR *out, size_t out_cch);

/* The four directions, bare: the arrows and WASD. They move a selection in the
 * taskbox grid, in the settings list and in the tab box - the language of
 * "where am I" rather than a function - and a window whose navigation had been
 * bound to something else could not be walked at all. Held with Ctrl or Alt
 * they are ordinary chords and this answers FALSE. */
BOOL rbx_key_is_navigation(RbxChord chord);

/* Adds a chord. Fails when the text is not a chord, when the action already has
 * RBX_KEY_MAX_BINDINGS of them, or when another action in the same context holds
 * it - out_conflict then names that action, because "already taken" without
 * saying by what is a dead end. */
BOOL rbx_key_add(int action, const WCHAR *chord_text, int *out_conflict);
BOOL rbx_key_remove(int action, const WCHAR *chord_text);
void rbx_key_clear(int action);
void rbx_key_reset(int action); /* back to the built-in default */
void rbx_key_reset_all(void);

/* ---- dispatch */
/* The action the chord runs in that context, or 0. */
int rbx_key_lookup(int context, UINT vk, UINT mods);
/* Ctrl/Alt/Shift/Win as they are right now, for a WM_KEYDOWN handler. */
UINT rbx_key_current_mods(void);
/* Convenience for the handlers: looks the chord up with the modifiers Windows
 * has at this instant. */
int rbx_key_lookup_now(int context, UINT vk);

/* ---- lifecycle */
void rbx_keys_load(void);
/* Re-registers the system hotkeys and rebuilds the accelerator tables. Called
 * whenever a binding changes; safe before the windows exist. */
void rbx_keys_apply(void);
/* The accelerator table the message loop translates, built from the widget
 * context. document_window picks the smaller set that a note or a command line
 * can live with. */
HACCEL rbx_keys_accel_table(BOOL document_window);
/* Gives the accelerator tables back, at shutdown. */
void rbx_keys_shutdown(void);

#endif /* RBX_KEYS_H */
