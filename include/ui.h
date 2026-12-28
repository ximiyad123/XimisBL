/* Ximi's Bootloader - monochrome UI renderer (platform independent) */
#ifndef XIMI_UI_H
#define XIMI_UI_H

#include "config.h"
#include "gfx.h"

#define UI_ENTRANCE_DURATION 0.50f
#define UI_BOOT_DURATION 0.90f    /* startup console slide */
#define UI_BOOTING_DURATION 0.80f /* "Booting ..." screen */

#define UI_HIT_NONE (-1)
#define UI_HIT_INFO (-2)
#define UI_HIT_POWER (-3)
#define UI_HIT_SETTINGS (-4)

typedef struct {
    int W, H;
    float u;                /* design scale unit */
    int portrait;

    float margin;           /* outer page margin */
    float brand_y, brand_size;

    XRect power_btn;        /* "Power Options", below the list */
    XRect settings_btn;     /* "Settings", beside Power Options */
    XRect info_btn;         /* hit box (larger than drawn circle) */
    float info_cx, info_cy, info_r;

    /* landscape left pane */
    int has_side;
    float side_x, side_y, side_w;

    /* shared title */
    float overline_y;
    float title_x, title_y, title_scale;

    /* list */
    float list_x, list_y, list_w, list_h;
    float row_h, row_gap, row_stride, row_radius, row_pad;
    int visible_rows;

    /* detail below list (portrait) */
    float details_y;
    float detail_line_gap;

    /* status + progress + boot button + footer */
    float status_y, status_h;
    float progress_y, progress_h;
    float footer_y;
    float footer_left_x, footer_right_x;

    /* information page */
    XRect back_btn;
    XRect info_sheet;       /* scroll viewport */
    XRect info_view;
    float info_x, info_w;
} Layout;

typedef struct {
    int W, H;
    const BootConfig *cfg;
    int selected;
    float sel_motion;       /* continuous selection index for sliding chrome */
    float scroll;           /* continuous index of top visible row */
    float entrance;         /* 0..1 list entrance animation */
    int power_menu;         /* cfg holds the Restart / Shut Down list */
    float info_press;       /* 0..1 info button pressed state */
    float back_press;       /* 0..1 info page back button pressed state */
    float power_motion;     /* 0..1 Power Options selection animation */
    float settings_motion;  /* 0..1 Settings selection animation */
    char clock[8];          /* "12:48" */
    char date[24];          /* "SAT 26 DEC" */
    char fw_vendor[64];
    char fw_revision[24];
    char display[48];
    float timeout_remaining;/* seconds, fractional */
    int timeout_total;      /* seconds; 0 = disabled */
    int timeout_running;
    int warnings;
    int pointer_visible;
    float pointer_x, pointer_y;
    int pointer_down;
    float info_scroll;
} UiState;

/* easing helpers */
float ui_clamp01(float v);
float ui_ease_out_cubic(float t);
float ui_ease_out_quint(float t);
float ui_ease_in_cubic(float t);
float ui_ease_in_out_cubic(float t);
float ui_smoothstep(float t);

/* Select the preset used by ui_layout and the renderers. */
void ui_set_theme(int theme);
int ui_theme(void);
void ui_layout(int width, int height, Layout *L);
void ui_draw_pointer(Gfx *g, const UiState *s, const Layout *L);

/* ximi-crashdump theme (ui_crashdump.c). booting is NULL on the menu. */
void crashdump_layout(int width, int height, Layout *L);
float crashdump_unit(int width, int height);
void crashdump_text(Gfx *g, float x, float y, const char *str, float scale, uint32_t rgb);
/* Page and title block shared with Settings. Returns the top of the black strip. */
float crashdump_header(Gfx *g, const UiState *s, const char *heading, int info);
void crashdump_render(Gfx *g, const UiState *s, const Layout *L, const BootEntry *booting);
void draw_icon(Gfx *g, IconId icon, float cx, float cy, float box, uint32_t rgb, uint32_t alpha);
/* Returns the maximum scroll offset of the page. */
float crashdump_render_info(Gfx *g, const UiState *s, const Layout *L);
void crashdump_render_message(Gfx *g, const UiState *s, const char *title, const char *subtitle,
                              const char *lines[], int line_count, const char *hint);

/* Top-level screens */
void ui_set_background_cache(uint32_t *pixels, int W, int H);
void ui_render_background(Gfx *g, int W, int H);
void ui_draw_button_pair(Gfx *g, const Layout *L, XRect r0, XRect r1, IconId i0, const char *l0,
                         IconId i1, const char *l1, float m0, float m1, float dx0, float dx1,
                         uint32_t a0, uint32_t a1);
void ui_render_menu(Gfx *g, const UiState *s);
void ui_render_info(Gfx *g, const UiState *s);
void ui_render_message(Gfx *g, const UiState *s, const char *title, const char *subtitle,
                       const char *lines[], int line_count, const char *hint, float t);

void ui_render_booting(Gfx *g, const UiState *s, const BootEntry *entry, float t);

/* Hit testing and scroll metrics */
int ui_menu_hit(const UiState *s, float x, float y);
int ui_info_hit_back(const UiState *s, float x, float y);
float ui_info_total_height(const UiState *s);
float ui_info_max_scroll(const UiState *s);

#endif /* XIMI_UI_H */
