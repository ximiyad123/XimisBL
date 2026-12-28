/* Ximi's Bootloader - "ximi-crashdump" theme (platform independent) */
#include "ui.h"
#include "font_vga.h"
#include "text.h"
#include "util.h"

#define C_ORANGE 0xFF5A00U
#define C_BLUE   0x2A10FFU
#define C_RED    0xF01810U
#define C_PURPLE 0x5A00FFU
#define C_YELLOW 0xFFE600U
#define C_CYAN   0xB4F4FFU
#define C_WHITE  0xFFFFFFU

#define BAR_FRAC 0.08f /* black strip under the orange area */

/* Design unit: 1.0 on a 1220 px wide portrait panel. */
float crashdump_unit(int W, int H) {
    float k = (float)W / 1220.0f;
    if (H < W) k = (float)H / 1220.0f;
    return k;
}

/* Nearest-neighbour VGA text, so the pixels stay hard-edged. */
void crashdump_text(Gfx *g, float x, float y, const char *str, float scale, uint32_t rgb) {
    for (; *str; str++, x += 8.0f * scale) {
        unsigned c = (unsigned char)*str;
        if (c < 32 || c > 126) c = '?';
        for (int row = 0; row < 16; row++) {
            uint8_t bits = font_vga[c - 32][row];
            for (int col = 0; bits; col++, bits = (uint8_t)(bits << 1)) {
                if (bits & 0x80)
                    gfx_fill(g, x + (float)col * scale, y + (float)row * scale, scale, scale,
                             rgb, 255);
            }
        }
    }
}

/* Orange page with the black strip; shared by every screen of the theme. */
static float draw_page(Gfx *g, const UiState *s) {
    float bottom = (float)s->H * (1.0f - BAR_FRAC);
    gfx_reset_clip(g);
    gfx_clear(g, C_ORANGE);
    gfx_fill(g, 0.0f, bottom, (float)s->W, (float)s->H - bottom, 0x000000U, 255);
    return bottom;
}

/* Character-wrapped text; returns the y below the last line. */
static float vga_wrap(Gfx *g, const UiState *s, float y, const char *str, uint32_t rgb) {
    float k = crashdump_unit(s->W, s->H), scale = 2.0f * k;
    char norm[512], line[161];
    int cols = (int)(((float)s->W - 4.0f * k) / (8.0f * scale));
    if (cols < 1) cols = 1;
    if (cols > 160) cols = 160;
    text_normalize(str, norm, sizeof(norm));
    int len = (int)xstrlen(norm);
    for (int off = 0; off < len; off += cols, y += 40.0f * k) {
        int n = len - off < cols ? len - off : cols;
        xmemcpy(line, norm + off, (size_t)n);
        line[n] = '\0';
        crashdump_text(g, 2.0f * k, y, line, scale, rgb);
    }
    return y;
}

/* same look and place as Back in Settings */
static void draw_back(Gfx *g, const Layout *L, float k, int on) {
    float bx = (float)L->back_btn.x, ty = (float)L->back_btn.y + (float)L->back_btn.h * 0.5f - 24.0f * k;
    if (on) crashdump_text(g, bx + 2.0f * k, ty, ">", 3.0f * k, C_WHITE);
    crashdump_text(g, bx + 48.0f * k, ty, "BACK", 3.0f * k, on ? C_WHITE : C_CYAN);
}

float crashdump_render_info(Gfx *g, const UiState *s, const Layout *L) {
    float k = crashdump_unit(s->W, s->H);
    const BootConfig *cfg = s->cfg;
    const BootEntry *e = &cfg->entries[s->selected];
    char buf[XBL_CMDLINE_CAP + 32];
    float bottom = draw_page(g, s);

    float top = 60.0f * k;
    float view = (float)L->back_btn.y - 20.0f * k - top;
    float y = top - s->info_scroll;
    gfx_set_clip(g, 0, (int)top, s->W, (int)view);

#define LINE(rgb, str) (y = vga_wrap(g, s, y, (str), (rgb)))
#define FIELD(...) (xsnprintf(buf, sizeof(buf), __VA_ARGS__), LINE(C_CYAN, buf))
#define SECTION(name) (y += 30.0f * k, LINE(C_RED, name), LINE(C_YELLOW, "-------------"))
    crashdump_text(g, 2.0f * k, y, "Information", 3.0f * k, C_RED);
    y += 70.0f * k;
    LINE(C_PURPLE, "Boot settings, firmware and the selected entry at a glance.");

    SECTION("SELECTED ENTRY");
    FIELD("%02d / %02d  %s", s->selected + 1, cfg->entry_count, e->name);
    FIELD("PATH: %s", e->path);
    FIELD("CMDLINE: %s", e->cmdline[0] ? e->cmdline : "none");
    FIELD("TYPE: %s  /  UEFI application (.efi)", icon_name(e->icon));

    SECTION("FIRMWARE & DISPLAY");
    FIELD("FIRMWARE: %s", s->fw_vendor[0] ? s->fw_vendor : "UEFI firmware");
    FIELD("REVISION: %s", s->fw_revision[0] ? s->fw_revision : "unknown");
    FIELD("DISPLAY: %s", s->display[0] ? s->display : "GOP frame buffer");
    FIELD("ENTRIES: %d loaded UEFI %s", cfg->entry_count,
          cfg->entry_count == 1 ? "entry" : "entries");
    FIELD("NOTICES: %d configuration %s", cfg->issue_count,
          cfg->issue_count == 1 ? "warning" : "warnings");

    SECTION("CONTROLS");
    LINE(C_CYAN, "UP / DOWN: Move the selection, or scroll this page");
    LINE(C_CYAN, "ENTER: Boot the selected entry");
    LINE(C_CYAN, "I / F1: Open this Information page (or press power twice)");
    LINE(C_CYAN, "ESC: Close this page, or cancel the auto-boot timer");
    LINE(C_CYAN, "TOUCH: Tap an entry to boot it, or tap Back");

    SECTION("NOTICES");
    if (!cfg->issue_count) LINE(C_CYAN, "No configuration warnings. Everything parsed cleanly.");
    for (int i = 0; i < cfg->issue_count; i++) FIELD("* %s", cfg->issues[i]);
#undef LINE
#undef FIELD
#undef SECTION

    float max = (y + s->info_scroll - top) - view;
    gfx_reset_clip(g);
    draw_back(g, L, k, s->back_press > 0.45f);
    return max > 0.0f ? max : 0.0f;
}

void crashdump_render_message(Gfx *g, const UiState *s, const char *title, const char *subtitle,
                              const char *lines[], int line_count, const char *hint) {
    float k = crashdump_unit(s->W, s->H);
    float bottom = draw_page(g, s);
    crashdump_text(g, 22.0f * k, 76.0f * k, title, 3.0f * k, C_RED);
    float y = vga_wrap(g, s, 166.0f * k, subtitle, C_PURPLE) + 40.0f * k;
    for (int i = 0; i < line_count; i++)
        if (lines[i]) y = vga_wrap(g, s, y, lines[i], C_CYAN);
    vga_wrap(g, s, bottom - 80.0f * k, hint, C_WHITE);
}

void crashdump_layout(int W, int H, Layout *L) {
    float k = crashdump_unit(W, H);
    L->list_x = 0.0f;
    L->list_w = (float)W;
    L->list_y = (L->portrait ? 640.0f : 500.0f) * k;
    L->row_h = 76.0f * k;
    L->row_gap = 20.0f * k;
    L->row_stride = L->row_h + L->row_gap;
    L->power_btn.x = 0.0f;
    L->power_btn.y = (float)H * (1.0f - BAR_FRAC) - 220.0f * k;
    L->power_btn.w = 520.0f * k;
    L->power_btn.h = 90.0f * k;
    L->settings_btn.x = L->power_btn.x + L->power_btn.w + 30.0f * k;
    L->settings_btn.y = L->power_btn.y;
    L->settings_btn.w = 460.0f * k;
    L->settings_btn.h = L->power_btn.h;
    L->list_h = L->power_btn.y - 20.0f * k - L->list_y;
    if (L->list_h < L->row_h) L->list_h = L->row_h;
    L->info_btn.x = (float)W - 190.0f * k; /* around the INFO label */
    L->info_btn.y = 46.0f * k;
    L->info_btn.w = 180.0f * k;
    L->info_btn.h = 140.0f * k;
}

float crashdump_header(Gfx *g, const UiState *s, const char *heading, int info) {
    float k = crashdump_unit(s->W, s->H);
    float body = 2.0f * k, title = 3.0f * k;
    float x = 2.0f * k;
    float bottom = draw_page(g, s);

    crashdump_text(g, 22.0f * k, 76.0f * k, "Ximi's", title, C_BLUE);
    crashdump_text(g, 22.0f * k + 7.0f * 8.0f * title, 76.0f * k, "Bootloader", title, C_RED);
    crashdump_text(g, x, 150.0f * k, "Your device has been successfully booted,", body, C_PURPLE);
    crashdump_text(g, x, 206.0f * k, "Welcome to Ximi's Bootloader!", body, C_PURPLE);
    crashdump_text(g, x, 270.0f * k, "--------------------------", body, C_YELLOW);
    if (info) { /* tappable, hidden once an entry is chosen */
        float ix = (float)s->W - 160.0f * k; /* five cells of title-size text */
        uint32_t info_rgb = s->info_press > 0.45f ? C_PURPLE : C_WHITE;
        crashdump_text(g, ix + 12.0f * k, 76.0f * k, "INFO", title, info_rgb);
        crashdump_text(g, ix, 118.0f * k, "-----", title, C_YELLOW);
    }
    crashdump_text(g, x, 372.0f * k, heading, body, C_CYAN);
    return bottom;
}

void crashdump_render(Gfx *g, const UiState *s, const Layout *L, const BootEntry *booting) {
    float k = crashdump_unit(s->W, s->H);
    float title = 3.0f * k, big = 4.0f * k;
    float x = 2.0f * k;
    char line[XBL_NAME_CAP + 16], name[XBL_NAME_CAP];
    float bottom = crashdump_header(
        g, s, s->power_menu ? "Power Options" : "Ximi's Bootloader booted successfully, choose a entry",
        !booting && !s->power_menu);

    if (!booting && !s->power_menu) {
        int sel_power = s->selected == s->cfg->entry_count;
        uint32_t rgb_p = sel_power ? C_WHITE : C_CYAN;
        float y = L->power_btn.y + (L->power_btn.h - 16.0f * title) * 0.5f;
        if (sel_power) crashdump_text(g, x, y, ">", title, rgb_p);
        crashdump_text(g, x + 48.0f * k, y, "Power Options", title, rgb_p);

        int sel_set = s->selected == s->cfg->entry_count + 1;
        uint32_t rgb_s = sel_set ? C_WHITE : C_CYAN;
        float sx = (float)L->settings_btn.x;
        if (sel_set) crashdump_text(g, sx + 2.0f * k, y, ">", title, rgb_s);
        crashdump_text(g, sx + 48.0f * k, y, "Settings", title, rgb_s);
    }

    int rows = s->cfg->entry_count - (s->power_menu ? 1 : 0);
    if (s->power_menu && !booting) draw_back(g, L, k, s->selected == rows);

    gfx_set_clip(g, 0, (int)L->list_y, s->W, (int)L->list_h);
    for (int i = 0; i < rows; i++) {
        float y = L->list_y + ((float)i - s->scroll) * L->row_stride;
        if (y + L->row_h < L->list_y || y > L->list_y + L->list_h) continue;
        int sel = i == s->selected;
        text_normalize(s->cfg->entries[i].name, name, sizeof(name));
        uint32_t rgb = sel ? C_WHITE : C_CYAN;
        float ty = y + (L->row_h - 16.0f * big) * 0.5f;
        if (sel) crashdump_text(g, x, ty, ">", big, rgb);
        crashdump_text(g, x + 64.0f * k, ty, name, big, rgb);
    }
    gfx_reset_clip(g);

    if (s->cfg->entry_count > L->visible_rows) {
        float n = (float)s->cfg->entry_count;
        float thumb = L->list_h * (float)L->visible_rows / n;
        float max = n - (float)L->visible_rows;
        float pos = s->scroll < max ? s->scroll / max : 1.0f;
        gfx_fill(g, (float)s->W - 10.0f * k, L->list_y + pos * (L->list_h - thumb), 6.0f * k, thumb,
                 C_YELLOW, 255);
    }

    line[0] = '\0';
    if (booting) {
        text_normalize(booting->name, name, sizeof(name));
        xsnprintf(line, sizeof(line), "Booting %s...", name);
    } else if (s->timeout_running && s->timeout_total > 0) {
        xsnprintf(line, sizeof(line), "Booting in %d", (int)(s->timeout_remaining + 0.999f));
    }
    float fit = ((float)s->W - 2.0f * x) / (8.0f * (float)(xstrlen(line) + 1));
    crashdump_text(g, x, bottom - 100.0f * k, line, fit < big ? fit : big, C_WHITE);
}
