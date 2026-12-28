/* Ximi's Bootloader - Settings, on-screen keyboard and file picker UI */
#include "settings.h"
#include "font_data.h"
#include "text.h"
#include "util.h"

/* monochrome: same palette as the boot menu */
#define C_INK      0xFAFAFAU
#define C_SOFT     0xCFCFCFU
#define C_CARD     0x0D0D0DU
#define C_CARD_SEL 0x181818U
#define C_BORDER   0x242424U

/* ximi-crashdump */
#define C_BLUE     0x2A10FFU
#define C_WHITE    0xFFFFFFU
#define C_CYAN     0xB4F4FFU
#define C_YELLOW   0xFFE600U

#define M_ON_PRIM  0x070707U

static float fmin_(float a, float b) { return a < b ? a : b; }
static float fmax_(float a, float b) { return a > b ? a : b; }

static int crash_theme(void) { return ui_theme() == XBL_THEME_XIMI_CRASHDUMP; }

/* Design unit of the active theme. */
static float theme_unit(const Layout *L) {
    return crash_theme() ? crashdump_unit(L->W, L->H) : L->u;
}

void ui_settings_layout(int W, int H, Layout *L) {
    ui_layout(W, H, L);
    float u = theme_unit(L);
    /* leave a line for status messages above the buttons */
    L->list_h = (float)L->power_btn.y - 76.0f * u - L->list_y;
    if (L->list_h < L->row_h) L->list_h = L->row_h;
    L->visible_rows = (int)((L->list_h + L->row_gap) / L->row_stride);
    if (L->visible_rows < 1) L->visible_rows = 1;
}

/* ---- page model -------------------------------------------------------- */

int ui_settings_list(SettingsState *st, int **sel, int **scroll, int *rows) {
    int buttons = 2;
    switch (st->page) {
    case SET_PAGE_ENTRIES:
        *sel = &st->entries_sel;
        *scroll = &st->entries_scroll;
        *rows = st->draft.entry_count + 1;
        buttons = 1;
        break;
    case SET_PAGE_FILES:
        *sel = &st->files_sel;
        *scroll = &st->files_scroll;
        *rows = st->file_count;
        buttons = 1;
        break;
    case SET_PAGE_EDIT:
        *sel = &st->edit_sel;
        *scroll = &st->edit_scroll;
        *rows = SET_EDIT_DONE;
        break;
    default:
        *sel = &st->main_sel;
        *scroll = &st->main_scroll;
        *rows = SET_MAIN_SAVE;
        break;
    }
    return *rows + buttons;
}

/* Read-only view of the same model for drawing and hit testing. */
static void list_view(const SettingsState *st, const Layout *L, int *sel, int *scroll,
                      int *rows, int *buttons) {
    int *ps, *pc;
    int total = ui_settings_list((SettingsState *)st, &ps, &pc, rows);
    *buttons = total - *rows;
    *sel = *ps;
    int max = *rows > L->visible_rows ? *rows - L->visible_rows : 0;
    *scroll = *pc < 0 ? 0 : (*pc > max ? max : *pc);
}

static XRect button_rect(const Layout *L, int i, int buttons) {
    if (buttons == 2) return i == 0 ? L->power_btn : L->settings_btn;
    XRect r = L->power_btn;
    if (!crash_theme()) r.x = (int)(((float)L->W - (float)r.w) * 0.5f);
    return r;
}

static void row_text(const SettingsState *st, int i, char *label, size_t lc, char *value,
                     size_t vc) {
    const BootConfig *d = &st->draft;
    const BootEntry *e = &st->entry_draft;
    label[0] = value[0] = '\0';
    if (st->page == SET_PAGE_MAIN) {
        static const char *names[SET_MAIN_SAVE] = {"Timeout", "Default entry", "Theme",
                                                   "Boot entries"};
        xstrlcpy(label, names[i], lc);
        if (i == SET_MAIN_TIMEOUT) {
            if (d->timeout_seconds <= 0) xstrlcpy(value, "Off", vc);
            else xsnprintf(value, vc, "%d s", d->timeout_seconds);
        } else if (i == SET_MAIN_DEFAULT) {
            int ok = d->default_index >= 0 && d->default_index < d->entry_count;
            xstrlcpy(value, ok ? d->entries[d->default_index].name : "none", vc);
        } else if (i == SET_MAIN_THEME) {
            xstrlcpy(value, d->theme == XBL_THEME_XIMI_CRASHDUMP ? "ximi-crashdump" : "monochrome",
                     vc);
        } else {
            xsnprintf(value, vc, "%d configured", d->entry_count);
        }
    } else if (st->page == SET_PAGE_ENTRIES) {
        if (i < d->entry_count) {
            xstrlcpy(label, d->entries[i].name, lc);
            xstrlcpy(value, d->entries[i].path, vc);
        } else {
            xstrlcpy(label, "Add entry", lc);
            xsnprintf(value, vc, "%d / %d", d->entry_count, XBL_MAX_ENTRIES);
        }
    } else if (st->page == SET_PAGE_EDIT) {
        static const char *names[SET_EDIT_DONE] = {"Name", "EFI file", "Icon", "Command line",
                                                   "Delete"};
        xstrlcpy(label, names[i], lc);
        if (i == SET_EDIT_NAME) xstrlcpy(value, e->name[0] ? e->name : "(not set)", vc);
        else if (i == SET_EDIT_FILE) xstrlcpy(value, e->path[0] ? e->path : "(choose .efi)", vc);
        else if (i == SET_EDIT_ICON) xstrlcpy(value, icon_name(e->icon), vc);
        else if (i == SET_EDIT_CMDLINE) xstrlcpy(value, e->cmdline[0] ? e->cmdline : "(none)", vc);
        else xstrlcpy(value, st->edit_index >= 0 ? "Remove entry" : "Discard", vc);
    } else {
        xstrlcpy(label, st->files[i], lc);
    }
}

static const char *page_title(const SettingsState *st) {
    switch (st->page) {
    case SET_PAGE_ENTRIES: return "Boot entries";
    case SET_PAGE_EDIT: return st->edit_index >= 0 ? "Edit entry" : "New entry";
    case SET_PAGE_FILES: return "Select EFI file";
    case SET_PAGE_OSK:
        return st->osk_target == OSK_TIMEOUT ? "Timeout (seconds)"
               : st->osk_target == OSK_NAME ? "Entry name" : "Command line";
    default: return "Settings";
    }
}

static const char *button_label(const SettingsState *st, int i, int buttons, IconId *icon) {
    if (buttons == 2 && i == 0) {
        *icon = ICON_SAVE;
        return st->page == SET_PAGE_EDIT ? "Done" : "Save";
    }
    *icon = ICON_EXIT;
    return "Back";
}

/* ---- on-screen keyboard geometry --------------------------------------- */

typedef struct {
    XRect r;
    char label[8];
    int kind;
    int ch;
    float weight;
} OskKey;

static OskKey make_key(int kind, int ch, const char *label, float weight) {
    OskKey k;
    xmemset(&k, 0, sizeof(k));
    k.kind = kind;
    k.ch = ch;
    k.weight = weight;
    if (label) xstrlcpy(k.label, label, sizeof(k.label));
    else k.label[0] = (char)ch;
    return k;
}

#define OSK_MAX 64

/* Keyboard docked to the bottom of the screen. Returns the key count. */
static int osk_build(const Layout *L, const SettingsState *st, OskKey *keys, float *tray_y) {
    float u = theme_unit(L);
    int timeout = st->osk_target == OSK_TIMEOUT;
    int nrows = timeout ? 5 : 6; /* the first row is the cursor arrows */
    float gap = 12.0f * u;
    float row_h = (L->portrait ? 120.0f : 82.0f) * u;
    float bottom = crash_theme() ? (float)L->H * 0.92f : (float)L->H;
    float pad_bottom = crash_theme() ? gap : (L->portrait ? 46.0f : 18.0f) * u;
    float full = (float)L->W;
    if (!L->portrait) full = fmin_(full, 1500.0f * u);
    float x0 = ((float)L->W - full) * 0.5f + gap;
    float w = full - gap * 2.0f;
    float y0 = bottom - pad_bottom - (float)nrows * row_h - (float)(nrows - 1) * gap;
    *tray_y = y0 - 20.0f * u;
    int count = 0;

    for (int r = 0; r < nrows; r++) {
        OskKey row[16];
        int n = 0;
        float units = 10.0f; /* row width in key units; spare space is centred */
        if (r == 0) {
            if (timeout) units = 4.0f;
            row[n++] = make_key(SET_HIT_KEY_LEFT, 0, "", units * 0.5f);
            row[n++] = make_key(SET_HIT_KEY_RIGHT, 0, "", units * 0.5f);
        } else if (timeout) {
            static const char *digits[3] = {"123", "456", "789"};
            units = 4.0f;
            if (r < 4) {
                for (int i = 0; i < 3; i++)
                    row[n++] = make_key(SET_HIT_KEY_CHAR, digits[r - 1][i], 0, 1.0f);
                if (r == 1) row[n++] = make_key(SET_HIT_KEY_DEL, 0, "", 1.0f);
                else if (r == 2) row[n++] = make_key(SET_HIT_KEY_CANCEL, 0, "", 1.0f);
                else row[n++] = make_key(SET_HIT_KEY_DONE, 0, "", 1.0f);
            } else {
                row[n++] = make_key(SET_HIT_NONE, 0, "", 1.0f);
                row[n++] = make_key(SET_HIT_KEY_CHAR, '0', 0, 1.0f);
                row[n++] = make_key(SET_HIT_NONE, 0, "", 2.0f);
            }
        } else if (r == 5) {
            row[n++] = make_key(SET_HIT_KEY_LAYER, 0, st->osk_symbols ? "ABC" : "?123", 1.5f);
            row[n++] = make_key(SET_HIT_KEY_CANCEL, 0, "", 1.0f);
            row[n++] = make_key(SET_HIT_KEY_CHAR, ',', 0, 1.0f);
            row[n++] = make_key(SET_HIT_KEY_SPACE, 0, "", 4.0f);
            row[n++] = make_key(SET_HIT_KEY_CHAR, '.', 0, 1.0f);
            row[n++] = make_key(SET_HIT_KEY_DONE, 0, "", 1.5f);
        } else {
            static const char *letters[4] = {"1234567890", "qwertyuiop", "asdfghjkl", "/zxcvbnm"};
            static const char *symbols[4] = {"1234567890", "@#$_&-+()|", "=\\[]{}<>^~`",
                                             "/*\"':;!?%"};
            const char *p = (st->osk_symbols ? symbols : letters)[r - 1];
            if (r == 4 && !st->osk_symbols) {
                row[n++] = make_key(SET_HIT_KEY_SHIFT, 0, "", 1.25f);
                units = 10.5f;
            }
            for (; *p; p++) {
                char c = *p;
                if (st->osk_shift && !st->osk_symbols && c >= 'a' && c <= 'z') c = (char)(c - 32);
                row[n++] = make_key(SET_HIT_KEY_CHAR, c, 0, 1.0f);
            }
            if (r == 4) {
                float wd = st->osk_symbols ? 1.5f : 1.25f;
                row[n++] = make_key(SET_HIT_KEY_DEL, 0, "", wd);
                if (st->osk_symbols) units = 10.5f;
            }
            if (r == 3 && st->osk_symbols) units = 11.0f;
        }
        float used = 0.0f;
        for (int i = 0; i < n; i++) used += row[i].weight;
        float cell = (w + gap) / units;
        float x = x0 + (units - used) * cell * 0.5f;
        float y = y0 + (float)r * (row_h + gap);
        for (int i = 0; i < n; i++) {
            float kw = row[i].weight * cell - gap;
            if (row[i].kind != SET_HIT_NONE && count < OSK_MAX) {
                row[i].r.x = (int)(x + 0.5f);
                row[i].r.y = (int)(y + 0.5f);
                row[i].r.w = (int)(kw + 0.5f);
                row[i].r.h = (int)(row_h + 0.5f);
                keys[count++] = row[i];
            }
            x += kw + gap;
        }
    }
    return count;
}

int ui_settings_key_count(const UiState *s, const SettingsState *st) {
    Layout L;
    OskKey keys[OSK_MAX];
    float tray;
    ui_settings_layout(s->W, s->H, &L);
    return osk_build(&L, st, keys, &tray);
}

void ui_settings_key(const UiState *s, const SettingsState *st, int i, int *kind, int *ch) {
    Layout L;
    OskKey keys[OSK_MAX];
    float tray;
    ui_settings_layout(s->W, s->H, &L);
    int n = osk_build(&L, st, keys, &tray);
    *kind = SET_HIT_NONE;
    *ch = 0;
    if (i >= 0 && i < n) {
        *kind = keys[i].kind;
        *ch = keys[i].kind == SET_HIT_KEY_CHAR ? keys[i].ch : 0;
    }
}

/* Backspace, shift, enter and hide-keyboard symbols. */
static void key_glyph(Gfx *g, int kind, float cx, float cy, float s, uint32_t rgb) {
    float t = s * 0.09f;
    if (kind == SET_HIT_KEY_DEL) {
        float l = cx - s * 0.52f, m = cx - s * 0.22f, r = cx + s * 0.46f, h = s * 0.32f;
        gfx_capsule(g, l, cy, m, cy - h, t, rgb, 255);
        gfx_capsule(g, m, cy - h, r, cy - h, t, rgb, 255);
        gfx_capsule(g, r, cy - h, r, cy + h, t, rgb, 255);
        gfx_capsule(g, r, cy + h, m, cy + h, t, rgb, 255);
        gfx_capsule(g, m, cy + h, l, cy, t, rgb, 255);
        float a = s * 0.13f, xx = cx + s * 0.10f;
        gfx_capsule(g, xx - a, cy - a, xx + a, cy + a, t, rgb, 255);
        gfx_capsule(g, xx - a, cy + a, xx + a, cy - a, t, rgb, 255);
    } else if (kind == SET_HIT_KEY_SHIFT) {
        static const float px[8] = {0.0f, 0.40f, 0.18f, 0.18f, -0.18f, -0.18f, -0.40f, 0.0f};
        static const float py[8] = {-0.40f, 0.02f, 0.02f, 0.36f, 0.36f, 0.02f, 0.02f, -0.40f};
        for (int i = 0; i < 7; i++)
            gfx_capsule(g, cx + px[i] * s, cy + py[i] * s, cx + px[i + 1] * s,
                        cy + py[i + 1] * s, t, rgb, 255);
    } else if (kind == SET_HIT_KEY_DONE) {
        gfx_capsule(g, cx - s * 0.34f, cy, cx - s * 0.10f, cy + s * 0.24f, t * 1.3f, rgb, 255);
        gfx_capsule(g, cx - s * 0.10f, cy + s * 0.24f, cx + s * 0.36f, cy - s * 0.24f, t * 1.3f,
                    rgb, 255);
    } else if (kind == SET_HIT_KEY_LEFT || kind == SET_HIT_KEY_RIGHT) {
        float d = kind == SET_HIT_KEY_LEFT ? -1.0f : 1.0f, a = s * 0.24f;
        gfx_capsule(g, cx - d * a * 0.5f, cy - a, cx + d * a * 0.5f, cy, t * 1.2f, rgb, 255);
        gfx_capsule(g, cx + d * a * 0.5f, cy, cx - d * a * 0.5f, cy + a, t * 1.2f, rgb, 255);
    } else if (kind == SET_HIT_KEY_CANCEL) {
        draw_icon(g, ICON_EXIT, cx, cy, s * 0.85f, rgb, 255);
    }
}

/* The typed text with the caret in place; returns the caret's index. */
static void xmemmove_(char *d, const char *s, size_t n) { /* forward copy, d <= s */
    while (n--) *d++ = *s++;
}

static int caret_line(const SettingsState *st, char *out) {
    int cur = st->osk_len - st->osk_back;
    xmemcpy(out, st->osk_buf, (size_t)cur);
    out[cur] = st->osk_back ? '|' : '_';
    xmemcpy(out + cur + 1, st->osk_buf + cur, (size_t)st->osk_back + 1);
    return cur;
}

static void draw_keyboard(Gfx *g, const UiState *s, const SettingsState *st, const Layout *L) {
    OskKey keys[OSK_MAX];
    float tray;
    int n = osk_build(L, st, keys, &tray);
    int crash = crash_theme();
    float u = theme_unit(L);
    /* monochrome slides the keyboard up; crashdump stays hard */
    float dy = 0.0f;
    if (!crash) {
        dy = (1.0f - ui_ease_out_cubic(ui_clamp01(s->entrance * 1.6f))) * ((float)L->H - tray);
    }
    for (int i = 0; i < n; i++) {
        const OskKey *k = &keys[i];
        float x = (float)k->r.x, y = (float)k->r.y + dy, w = (float)k->r.w, h = (float)k->r.h;
        int sel = i == st->osk_sel;
        uint32_t fg;
        if (crash) { /* bare text on orange, the selected key is a blue block */
            if (sel) gfx_fill(g, x, y, w, h, C_BLUE, 255);
            fg = (k->kind == SET_HIT_KEY_SHIFT && st->osk_shift) ? C_YELLOW : C_WHITE;
        } else {
            int pill = k->kind == SET_HIT_KEY_LAYER || k->kind == SET_HIT_KEY_DONE;
            /* same cards as the boot menu; solid white only for active shift */
            int on = k->kind == SET_HIT_KEY_SHIFT && st->osk_shift;
            uint32_t fill = on ? C_INK : (sel ? C_CARD_SEL : C_CARD);
            fg = on ? M_ON_PRIM : C_INK;
            float r = pill ? h * 0.5f : fmin_(L->row_radius, h * 0.24f);
            gfx_fill_round(g, x, y, w, h, r, fill, 255);
            gfx_stroke_round(g, x, y, w, h, r,
                             sel ? 2.4f * fmax_(0.8f, u) : fmax_(1.1f, 1.2f * u),
                             sel ? (on ? C_SOFT : C_INK) : C_BORDER, 255);
        }
        float cx = x + w * 0.5f, cy = y + h * 0.5f;
        const char *text = k->label;
        if (crash) { /* words and VGA letters only, never icons */
            if (k->kind == SET_HIT_KEY_DEL) text = "BKSP";
            else if (k->kind == SET_HIT_KEY_DONE) text = "Done";
            else if (k->kind == SET_HIT_KEY_SHIFT) text = "SHIFT";
            else if (k->kind == SET_HIT_KEY_CANCEL) text = "BACK";
            else if (k->kind == SET_HIT_KEY_SPACE) text = "SPACE";
            else if (k->kind == SET_HIT_KEY_LEFT) text = "<-";
            else if (k->kind == SET_HIT_KEY_RIGHT) text = "->";
        }
        if (text[0]) {
            if (crash) {
                float ts = 3.0f * u;
                float len = (float)xstrlen(text);
                if (len * 8.0f * ts > w - 8.0f * u) ts = (w - 8.0f * u) / (len * 8.0f);
                crashdump_text(g, cx - len * 4.0f * ts, cy - 8.0f * ts, text, ts, fg);
            } else {
                float ts = (k->kind == SET_HIT_KEY_CHAR ? 1.0f : 0.75f) * u;
                float lh = (float)font_ui.line_height * ts;
                text_draw_centered(g, &font_ui, cx, cy - lh * 0.5f, k->label, ts, fg, 255, 0.0f);
            }
        } else if (k->kind != SET_HIT_KEY_SPACE) {
            key_glyph(g, k->kind, cx, cy, fmin_(w, h) * 0.55f, fg);
        }
    }
}

/* ---- page renderers ---------------------------------------------------- */

/* VGA text cut to max_w pixels, ending in ".." */
static void vga_fit(Gfx *g, float x, float y, const char *str, float scale, uint32_t rgb,
                    float max_w) {
    char norm[256];
    text_normalize(str, norm, sizeof(norm));
    int cols = (int)(max_w / (8.0f * scale));
    if (cols < 1) return;
    if ((int)xstrlen(norm) > cols) {
        if (cols >= 2) {
            norm[cols - 2] = '.';
            norm[cols - 1] = '.';
        }
        norm[cols] = '\0';
    }
    crashdump_text(g, x, y, norm, scale, rgb);
}

static void render_crash(Gfx *g, const UiState *s, const SettingsState *st, const Layout *L) {
    float k = crashdump_unit(s->W, s->H);
    float W = (float)s->W, x = 2.0f * k, big = 4.0f * k, small = 2.0f * k, title = 3.0f * k;
    crashdump_header(g, s, page_title(st), 0);

    if (st->page == SET_PAGE_OSK) {
        /* the typed text, with a cursor; keeps the tail visible */
        int cols = (int)((W - 4.0f * x) / (8.0f * title)) - 1;
        char line[XBL_CMDLINE_CAP + 2];
        int cur = caret_line(st, line);
        int start = cur > cols ? cur - cols : 0;
        if ((int)xstrlen(line) > start + cols + 1) line[start + cols + 1] = '\0';
        xmemmove_(line, line + start, xstrlen(line + start) + 1);
        crashdump_text(g, x, L->list_y, line, title, C_WHITE);
        if (st->message[0])
            crashdump_text(g, x, L->list_y + 70.0f * k, st->message, small, C_YELLOW);
        draw_keyboard(g, s, st, L);
        return;
    }

    int sel, scroll, rows, buttons;
    list_view(st, L, &sel, &scroll, &rows, &buttons);
    gfx_set_clip(g, 0, (int)L->list_y, s->W, (int)L->list_h);
    for (int i = scroll; i < rows && i < scroll + L->visible_rows; i++) {
        char label[XBL_CMDLINE_CAP], value[XBL_CMDLINE_CAP];
        row_text(st, i, label, sizeof(label), value, sizeof(value));
        float y = L->list_y + (float)(i - scroll) * L->row_stride;
        int on = i == sel;
        uint32_t rgb = on ? C_WHITE : C_CYAN;
        float scale = st->page == SET_PAGE_FILES ? title : big;
        float ty = y + (L->row_h - 16.0f * scale) * 0.5f;
        float lx = x + 64.0f * k;
        float room = W - lx - 24.0f * k;
        float lw = (float)xstrlen(label) * 8.0f * scale;
        if (value[0]) lw = fmin_(lw, room * 0.55f);
        else lw = room;
        if (on) crashdump_text(g, x, ty, ">", scale, rgb);
        vga_fit(g, lx, ty, label, scale, rgb, lw);
        if (value[0]) {
            float vmax = room - lw - 24.0f * k;
            float vw = fmin_((float)xstrlen(value) * 8.0f * small, vmax);
            vga_fit(g, W - 24.0f * k - vw, y + (L->row_h - 16.0f * small) * 0.5f, value, small,
                    on ? C_WHITE : C_YELLOW, vmax);
        }
    }
    gfx_reset_clip(g);
    if (st->page == SET_PAGE_FILES && !rows)
        crashdump_text(g, x, L->list_y, "No .efi files found.", small, C_WHITE);
    if (rows > L->visible_rows) {
        float thumb = L->list_h * (float)L->visible_rows / (float)rows;
        float pos = (float)scroll / (float)(rows - L->visible_rows);
        gfx_fill(g, W - 10.0f * k, L->list_y + pos * (L->list_h - thumb), 6.0f * k, thumb,
                 C_YELLOW, 255);
    }
    if (st->message[0])
        vga_fit(g, x, (float)L->power_btn.y - 54.0f * k, st->message, small, C_WHITE, W - 2.0f * x);

    for (int i = 0; i < buttons; i++) {
        XRect r = button_rect(L, i, buttons);
        IconId icon;
        const char *label = button_label(st, i, buttons, &icon);
        int on = sel == rows + i;
        uint32_t rgb = on ? C_WHITE : C_CYAN;
        float bx = (float)r.x, cy = (float)r.y + (float)r.h * 0.5f;
        if (on) crashdump_text(g, bx + 2.0f * k, cy - 8.0f * title, ">", title, rgb);
        char caps[8];
        int j = 0;
        for (; label[j] && j < 7; j++)
            caps[j] = label[j] >= 'a' && label[j] <= 'z' ? (char)(label[j] - 32) : label[j];
        caps[j] = '\0';
        crashdump_text(g, bx + 48.0f * k, cy - 8.0f * title, caps, title, rgb);
    }
}

/* Staggered slide from the right, as on the boot menu. */
static float slide(const UiState *s, const Layout *L, int slot, uint32_t *alpha) {
    if (slot > 9) slot = 9;
    float p = ui_clamp01((ui_clamp01(s->entrance) - (float)slot * 0.04f) / 0.64f);
    *alpha = (uint32_t)(ui_smoothstep(ui_clamp01(p * 2.4f)) * 255.0f + 0.5f);
    return (1.0f - ui_ease_out_cubic(p)) * (L->list_w * 0.40f + 56.0f * L->u);
}

static void render_mono(Gfx *g, const UiState *s, const SettingsState *st, const Layout *L) {
    float u = L->u;
    ui_render_background(g, s->W, s->H);

    float scale = (L->portrait ? 0.85f : 0.75f) * u;
    float tw = text_width(&font_title, page_title(st), scale, 0.0f);
    if (tw > L->list_w) scale *= L->list_w / tw;
    text_draw_centered(g, &font_title, L->title_x, L->title_y, page_title(st), scale, C_INK, 255,
                       0.0f);

    float x = L->list_x, w = L->list_w, rh = L->row_h;
    if (st->page == SET_PAGE_OSK) {
        float fy = L->list_y, fh = rh;
        gfx_fill_round(g, x, fy, w, fh, L->row_radius, C_CARD, 255);
        gfx_stroke_round(g, x, fy, w, fh, L->row_radius, fmax_(1.2f, 1.4f * u), C_BORDER, 255);
        float ts = 0.9f * u;
        char disp[XBL_CMDLINE_CAP + 2];
        int cur = caret_line(st, disp), start = 0;
        float room = w - 2.0f * L->row_pad;
        while (start < cur && text_width(&font_mono, disp + start, ts, 0.2f) > room) {
            /* drop from the head only while the text before the cursor is too wide */
            char keep = disp[cur + 1];
            disp[cur + 1] = '\0';
            int wide = text_width(&font_mono, disp + start, ts, 0.2f) > room;
            disp[cur + 1] = keep;
            if (!wide) break;
            start++;
        }
        for (int n = (int)xstrlen(disp);
             n > cur + 1 && text_width(&font_mono, disp + start, ts, 0.2f) > room;)
            disp[--n] = '\0';
        xmemmove_(disp, disp + start, xstrlen(disp + start) + 1);
        text_draw(g, &font_mono, x + L->row_pad,
                  fy + (fh - (float)font_mono.line_height * ts) * 0.5f, disp, ts, C_INK, 255, 0.2f);
        if (st->message[0])
            text_draw_centered(g, &font_body, L->title_x, fy + fh + 14.0f * u, st->message,
                               0.9f * u, C_SOFT, 255, 0.0f);
        draw_keyboard(g, s, st, L);
        return;
    }

    int sel, scroll, rows, buttons;
    list_view(st, L, &sel, &scroll, &rows, &buttons);
    int end = scroll + L->visible_rows < rows ? scroll + L->visible_rows : rows;
    gfx_set_clip(g, (int)x - 3, (int)L->list_y - 3, (int)w + 6, (int)L->list_h + 6);
    for (int i = scroll; i < end; i++) {
        uint32_t a;
        float dx = slide(s, L, i - scroll, &a);
        float y = L->list_y + (float)(i - scroll) * L->row_stride;
        gfx_fill_round(g, x + dx, y, w, rh, L->row_radius, C_CARD, 255);
        gfx_stroke_round(g, x + dx, y, w, rh, L->row_radius, fmax_(1.1f, 1.2f * u), C_BORDER, 255);
    }
    /* sliding selection; fades out when a bottom button has focus */
    float on_list = ui_clamp01((float)rows - st->sel_motion);
    if (rows > 0 && on_list > 0.0f) {
        float m = fmin_(st->sel_motion, (float)(rows - 1));
        float y = L->list_y + (m - (float)scroll) * L->row_stride;
        uint32_t a;
        float dx = slide(s, L, sel - scroll > 0 ? sel - scroll : 0, &a);
        uint32_t al = (uint32_t)(on_list * (float)a);
        gfx_fill_round(g, x + dx, y, w, rh, L->row_radius, C_CARD_SEL, al);
        gfx_stroke_round(g, x + dx, y, w, rh, L->row_radius, 2.4f * fmax_(0.8f, u), C_INK, al);
    }
    float ls = (L->portrait ? 1.0f : 0.80f) * u, vs = (L->portrait ? 1.0f : 0.80f) * u;
    if (st->page == SET_PAGE_FILES) ls *= 0.75f;
    for (int i = scroll; i < end; i++) {
        char label[XBL_CMDLINE_CAP], value[XBL_CMDLINE_CAP];
        row_text(st, i, label, sizeof(label), value, sizeof(value));
        uint32_t a;
        float dx = slide(s, L, i - scroll, &a);
        float y = L->list_y + (float)(i - scroll) * L->row_stride;
        float room = w - 2.0f * L->row_pad;
        float lw = room;
        if (value[0]) lw = fmin_(text_width(&font_ui, label, ls, 0.0f) + 2.0f, room * 0.55f);
        text_draw_truncated(g, &font_ui, x + dx + L->row_pad,
                            y + (rh - (float)font_ui.line_height * ls) * 0.5f, lw, label, ls,
                            C_INK, a, 0.0f);
        if (value[0]) {
            float vmax = room - lw - 24.0f * u;
            float vw = text_width(&font_mono, value, vs, 0.4f);
            float vy = y + (rh - (float)font_mono.line_height * vs) * 0.5f;
            float right = x + dx + w - L->row_pad;
            if (vw <= vmax)
                text_draw_right(g, &font_mono, right, vy, value, vs, C_SOFT, a, 0.4f);
            else
                text_draw_truncated(g, &font_mono, right - vmax, vy, vmax, value, vs, C_SOFT, a,
                                    0.4f);
        }
    }
    gfx_reset_clip(g);
    if (st->page == SET_PAGE_FILES && !rows)
        text_draw_centered(g, &font_body, L->title_x, L->list_y + 40.0f * u,
                           "No .efi files found.", u, C_SOFT, 255, 0.0f);
    if (rows > L->visible_rows) {
        float thumb = fmax_(44.0f * u, L->list_h * (float)L->visible_rows / (float)rows);
        float t = (float)scroll / (float)(rows - L->visible_rows);
        float tx = x + w + 14.0f * u;
        gfx_fill_round(g, tx, L->list_y, 4.0f * u, L->list_h, 2.0f * u, 0xFFFFFFu, 26);
        gfx_fill_round(g, tx, L->list_y + t * (L->list_h - thumb), 4.0f * u, thumb, 2.0f * u,
                       0xFFFFFFu, 150);
    }
    if (st->message[0])
        text_draw_centered(g, &font_body, L->title_x, (float)L->power_btn.y - 56.0f * u,
                           st->message, 0.9f * u, C_SOFT, 255, 0.0f);

    if (buttons == 2) {
        IconId i0, i1;
        const char *l0 = button_label(st, 0, 2, &i0), *l1 = button_label(st, 1, 2, &i1);
        uint32_t a0, a1;
        float d0 = slide(s, L, 4, &a0), d1 = slide(s, L, 5, &a1);
        ui_draw_button_pair(g, L, button_rect(L, 0, 2), button_rect(L, 1, 2), i0, l0, i1, l1,
                            ui_clamp01(st->btn_motion[0]), ui_clamp01(st->btn_motion[1]), d0, d1,
                            a0, a1);
    } else {
        int i = 0;
        XRect r = button_rect(L, i, buttons);
        IconId icon;
        const char *label = button_label(st, i, buttons, &icon);
        uint32_t a;
        float dx = slide(s, L, 4 + i, &a);
        float m = ui_clamp01(st->btn_motion[i]);
        float bx = (float)r.x + dx, by = (float)r.y, bw = (float)r.w, bh = (float)r.h;
        gfx_fill_round(g, bx, by, bw, bh, bh * 0.5f, xlerp_rgb(C_CARD, C_CARD_SEL, m), a);
        gfx_stroke_round(g, bx, by, bw, bh, bh * 0.5f, fmax_(1.2f, (1.2f + 1.2f * m) * u),
                         xlerp_rgb(C_BORDER, C_INK, m), a);
        float ts = 0.8f * (bh / (90.0f * u)) * u, box = bh * 0.46f;
        float lw = text_width(&font_ui, label, ts, 0.0f);
        float ix = bx + (bw - lw - box - 18.0f * u) * 0.5f;
        draw_icon(g, icon, ix + box * 0.5f, by + bh * 0.5f, box, C_INK, a);
        text_draw(g, &font_ui, ix + box + 18.0f * u,
                  by + (bh - (float)font_ui.line_height * ts) * 0.5f, label, ts, C_INK, a, 0.0f);
    }
}

void ui_settings_render(Gfx *g, const UiState *s, const SettingsState *st) {
    Layout L;
    ui_settings_layout(s->W, s->H, &L);
    if (crash_theme()) render_crash(g, s, st, &L);
    else render_mono(g, s, st, &L);
    ui_draw_pointer(g, s, &L);
}

/* ---- hit testing ------------------------------------------------------- */

static int in_rect(float x, float y, XRect r) {
    return x >= (float)r.x && x <= (float)r.x + (float)r.w && y >= (float)r.y &&
           y <= (float)r.y + (float)r.h;
}

int ui_settings_hit(const UiState *s, const SettingsState *st, float x, float y,
                    int *kind, int *index) {
    Layout L;
    ui_settings_layout(s->W, s->H, &L);
    *kind = SET_HIT_NONE;
    *index = 0;

    if (st->page == SET_PAGE_OSK) {
        OskKey keys[OSK_MAX];
        float tray;
        int n = osk_build(&L, st, keys, &tray);
        for (int i = 0; i < n; i++) {
            if (!in_rect(x, y, keys[i].r)) continue;
            *kind = keys[i].kind;
            *index = keys[i].kind == SET_HIT_KEY_CHAR ? keys[i].ch : 0;
            return 1;
        }
        return 0;
    }

    int sel, scroll, rows, buttons;
    list_view(st, &L, &sel, &scroll, &rows, &buttons);
    int row_kind = st->page == SET_PAGE_MAIN ? SET_HIT_MAIN_ROW
                   : st->page == SET_PAGE_ENTRIES ? SET_HIT_ENTRY_ROW
                   : st->page == SET_PAGE_EDIT ? SET_HIT_EDIT_ROW : SET_HIT_FILE_ROW;
    for (int i = 0; i < buttons; i++) {
        if (!in_rect(x, y, button_rect(&L, i, buttons))) continue;
        if (buttons == 2 && i == 0) {
            *kind = row_kind;
            *index = rows; /* Save / Done */
        } else {
            *kind = SET_HIT_BACK;
        }
        return 1;
    }
    if (x < L.list_x || x > L.list_x + L.list_w || y < L.list_y || y > L.list_y + L.list_h)
        return 0;
    int slot = (int)((y - L.list_y) / L.row_stride);
    if (slot >= L.visible_rows || slot + scroll >= rows ||
        y - L.list_y - (float)slot * L.row_stride > L.row_h)
        return 0;
    *kind = row_kind;
    *index = slot + scroll;
    return 1;
}
