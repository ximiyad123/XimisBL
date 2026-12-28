/* Ximi's Bootloader - Settings UI state and rendering */
#ifndef XIMI_SETTINGS_H
#define XIMI_SETTINGS_H

#include "config.h"
#include "ui.h"

#define XBL_MAX_EFI_FILES 96

enum {
    SET_PAGE_MAIN = 0,
    SET_PAGE_ENTRIES,
    SET_PAGE_EDIT,
    SET_PAGE_OSK,
    SET_PAGE_FILES
};

enum { OSK_TIMEOUT = 0, OSK_NAME, OSK_CMDLINE };

enum {
    SET_MAIN_TIMEOUT = 0,
    SET_MAIN_DEFAULT,
    SET_MAIN_THEME,
    SET_MAIN_ENTRIES,
    SET_MAIN_SAVE,
    SET_MAIN_BACK,
    SET_MAIN_COUNT
};

enum {
    SET_EDIT_NAME = 0,
    SET_EDIT_FILE,
    SET_EDIT_ICON,
    SET_EDIT_CMDLINE,
    SET_EDIT_DELETE,
    SET_EDIT_DONE, /* Done and Back are the bottom buttons */
    SET_EDIT_BACK,
    SET_EDIT_COUNT
};

enum {
    SET_HIT_NONE = 0,
    SET_HIT_BACK,
    SET_HIT_MAIN_ROW,
    SET_HIT_ENTRY_ROW,
    SET_HIT_EDIT_ROW,
    SET_HIT_FILE_ROW,
    SET_HIT_KEY_CHAR,
    SET_HIT_KEY_SHIFT,
    SET_HIT_KEY_LAYER,
    SET_HIT_KEY_SPACE,
    SET_HIT_KEY_DEL,
    SET_HIT_KEY_DONE,
    SET_HIT_KEY_CANCEL,
    SET_HIT_KEY_LEFT,
    SET_HIT_KEY_RIGHT
};

typedef struct {
    int page;
    int main_sel;
    int entries_sel;
    int entries_scroll;
    int edit_sel;
    int edit_index;          /* -1 when adding a new entry */
    BootEntry entry_draft;
    int osk_target;
    int osk_len;
    int osk_back;            /* characters to the right of the cursor */
    int osk_cap;
    int osk_shift;
    int osk_symbols;
    int osk_sel;             /* key focused by the volume keys */
    int main_scroll;
    int edit_scroll;
    int anim_page;           /* page the entrance animation belongs to */
    uint64_t anim_start;
    float sel_motion;        /* sliding selection chrome */
    float btn_motion[2];     /* bottom button focus */
    char osk_buf[XBL_CMDLINE_CAP];
    int file_count;
    int files_sel;
    int files_scroll;
    char files[XBL_MAX_EFI_FILES][XBL_PATH_CAP];
    char message[128];
    BootConfig draft;        /* edited copy; only applied when Save is pressed */
} SettingsState;

void ui_settings_render(Gfx *g, const UiState *s, const SettingsState *st);
int ui_settings_hit(const UiState *s, const SettingsState *st, float x, float y,
                    int *kind, int *index);

/* Layout with room for the bottom buttons and status line. */
void ui_settings_layout(int width, int height, Layout *L);
/* Selection and scroll of the current list page. Returns rows + bottom buttons. */
int ui_settings_list(SettingsState *st, int **sel, int **scroll, int *rows);
int ui_settings_key_count(const UiState *s, const SettingsState *st);
void ui_settings_key(const UiState *s, const SettingsState *st, int i, int *kind, int *ch);

#endif /* XIMI_SETTINGS_H */
