/* Ximi's Bootloader - monochrome UI renderer
 *
 * Pure software drawing on top of gfx/text.  No UEFI dependencies live here,
 * which also lets tools/preview.c render the exact same pixels on the host.
 */
#include "ui.h"
#include "font_data.h"
#include "icons.h"
#include "text.h"
#include "util.h"

/* ---- palette ----------------------------------------------------------- */
#define C_BG_TOP   0x0A0A0AU
#define C_BG_BOT   0x050505U
#define C_INK      0xFAFAFAU
#define C_SOFT     0xCFCFCFU
#define C_MUTED    0x8C8C8CU
#define C_DIM      0x606060U
#define C_FAINT    0x383838U
#define C_CARD     0x0D0D0DU
#define C_CARD_SEL 0x181818U
#define C_BORDER   0x242424U
#define C_BLACK    0x070707U

static float fabs_(float v) { return v < 0 ? -v : v; }
static float fmin_(float a, float b) { return a < b ? a : b; }
static float fmax_(float a, float b) { return a > b ? a : b; }
static float clamp_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float ui_clamp01(float v) { return clamp_(v, 0.0f, 1.0f); }
float ui_ease_out_cubic(float t) {
    t = ui_clamp01(t);
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}
float ui_ease_out_quint(float t) {
    t = ui_clamp01(t);
    float u = 1.0f - t;
    return 1.0f - u * u * u * u * u;
}
float ui_ease_in_cubic(float t) {
    t = ui_clamp01(t);
    return t * t * t;
}
float ui_ease_in_out_cubic(float t) {
    t = ui_clamp01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - 8.0f * (1.0f - t) * (1.0f - t) * (1.0f - t);
}
float ui_smoothstep(float t) {
    t = ui_clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

/* ---- layout ------------------------------------------------------------ */

static int g_theme = XBL_THEME_MONOCHROME;

void ui_set_theme(int theme) { g_theme = theme; }
int ui_theme(void) { return g_theme; }

void ui_layout(int W, int H, Layout *L) {
    xmemset(L, 0, sizeof(*L));
    L->W = W;
    L->H = H;
    L->portrait = (H * 100 > W * 116);

    if (L->portrait) {
        float u = fmin_((float)W / 1080.0f, (float)H / 2000.0f);
        if (u < 0.05f) u = 0.05f;
        L->u = u;
        float cw = 1080.0f * u;
        float content_x = ((float)W - cw) * 0.5f + 60.0f * u;
        float list_w = 960.0f * u;
        L->margin = content_x;
        L->brand_y = 58.0f * u;
        L->brand_size = 40.0f * u;
        L->overline_y = 146.0f * u;
        L->title_x = (float)W * 0.5f;
        L->title_y = 170.0f * u;
        L->title_scale = u;
        L->list_x = content_x;
        L->list_y = 334.0f * u;
        L->list_w = list_w;
        L->row_h = 130.0f * u;
        L->row_gap = 14.0f * u;
        L->row_stride = L->row_h + L->row_gap;
        L->row_radius = 28.0f * u;
        L->row_pad = 36.0f * u;
        L->progress_y = (float)H - 270.0f * u;
        L->status_y = L->progress_y - 40.0f * u;
        L->status_h = 28.0f * u;
        L->progress_h = 4.0f * u;
        L->list_h = (L->status_y - 126.0f * u) - L->list_y;
        if (L->list_h < 120.0f * u) L->list_h = 120.0f * u;
        L->details_y = L->list_y + L->list_h + 22.0f * u;
        L->detail_line_gap = 42.0f * u;
        L->footer_y = (float)H - 224.0f * u;
        L->footer_left_x = L->margin;
        L->footer_right_x = (float)W - L->margin;
        L->info_cx = (float)W - L->margin - 22.0f * u;
        L->info_cy = L->brand_y + 20.0f * u;
        L->info_r = 22.0f * u;
        L->info_btn.x = L->info_cx - 44.0f * u;
        L->info_btn.y = L->info_cy - 44.0f * u;
        L->info_btn.w = 88.0f * u;
        L->info_btn.h = 88.0f * u;
    } else {
        float s = (float)H / 1080.0f;
        if (s < 0.05f) s = 0.05f;
        L->u = s;
        float m = 64.0f * s;
        L->margin = m;
        L->brand_y = 50.0f * s;
        L->brand_size = 42.0f * s;
        float rx = (float)W * 0.385f;
        float min_rx = m + (float)W * 0.28f + 56.0f * s;
        if (rx < min_rx) rx = min_rx;
        if (rx > (float)W - m - 460.0f * s) rx = (float)W - m - 460.0f * s;
        if (rx < m + 280.0f * s) rx = m + 280.0f * s;
        L->has_side = 1;
        L->side_x = m;
        L->side_y = 0.0f;
        L->side_w = rx - m - 54.0f * s;
        if (L->side_w < 200.0f * s) L->side_w = 200.0f * s;
        L->overline_y = 58.0f * s;
        L->title_x = rx;
        L->title_y = 86.0f * s;
        L->title_scale = 0.78f * s;
        L->list_x = rx;
        L->list_y = 190.0f * s;
        L->list_w = (float)W - rx - m;
        L->row_h = 88.0f * s;
        L->row_gap = 10.0f * s;
        L->row_stride = L->row_h + L->row_gap;
        L->row_radius = 22.0f * s;
        L->row_pad = 26.0f * s;
        L->progress_y = (float)H - 70.0f * s;
        L->status_y = L->progress_y - 36.0f * s;
        L->status_h = 24.0f * s;
        L->progress_h = 4.0f * s;
        L->list_h = (L->status_y - 46.0f * s) - L->list_y;
        if (L->list_h < 90.0f * s) L->list_h = 90.0f * s;
        L->footer_y = (float)H - 58.0f * s;
        L->footer_left_x = m;
        L->footer_right_x = (float)W - m;
        L->info_cx = (float)W - m - 18.0f * s;
        L->info_cy = m;
        L->info_r = 21.0f * s;
        L->info_btn.x = L->info_cx - 44.0f * s;
        L->info_btn.y = L->info_cy - 44.0f * s;
        L->info_btn.w = 88.0f * s;
        L->info_btn.h = 88.0f * s;
    }

    /* Menu: one centred column of entries and the name underneath. */
    {
        float u = L->u;
        L->list_w = L->portrait ? 960.0f * u : fmin_(900.0f * u, (float)W - 2.0f * L->margin);
        L->list_x = ((float)W - L->list_w) * 0.5f;
        L->list_y = (L->portrait ? 300.0f : 180.0f) * u;
        L->title_x = (float)W * 0.5f;
        L->title_y = (L->portrait ? 130.0f : 50.0f) * u;
        L->footer_y = (float)H - (L->portrait ? 130.0f : 66.0f) * u;
        L->progress_y = L->footer_y - 34.0f * u;
        L->list_h = L->progress_y - 80.0f * u - L->list_y; /* room for countdown */
        if (L->list_h < 90.0f * u) L->list_h = 90.0f * u;
    }

    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        crashdump_layout(W, H, L);
    } else {
        float u = L->u, bh = (L->portrait ? 90.0f : 66.0f) * u;
        float gap = 20.0f * u;
        float bw = (L->list_w - gap) * 0.5f;
        if (bw > 460.0f * u) bw = 460.0f * u;
        float total = bw * 2.0f + gap;
        float bx = ((float)W - total) * 0.5f;
        float by = L->progress_y - 70.0f * u - bh;
        L->power_btn.x = bx;
        L->power_btn.y = by;
        L->power_btn.w = bw;
        L->power_btn.h = bh;
        L->settings_btn.x = bx + bw + gap;
        L->settings_btn.y = by;
        L->settings_btn.w = bw;
        L->settings_btn.h = bh;
        L->list_h = by - 20.0f * u - L->list_y;
        if (L->list_h < 90.0f * u) L->list_h = 90.0f * u;
    }

    L->visible_rows = (int)((L->list_h + L->row_gap * 0.5f) / L->row_stride);
    if (L->visible_rows < 1) L->visible_rows = 1;
    if (L->visible_rows > 24) L->visible_rows = 24;

    /* Information's Back sits exactly where Settings puts its lone Back. */
    L->back_btn = L->power_btn;
    if (g_theme != XBL_THEME_XIMI_CRASHDUMP) L->back_btn.x = (int)(((float)W - (float)L->back_btn.w) * 0.5f);

    /* Information page geometry (computed for the current orientation). */
    float u = L->u;
    float sheet_w, sheet_x, view_y, view_bottom;
    if (L->portrait) {
        sheet_w = L->list_w;
        sheet_x = L->margin;
        view_y = 138.0f * u;
        view_bottom = (float)L->back_btn.y - 24.0f * u;
    } else {
        sheet_w = 1000.0f * u;
        if (sheet_w > (float)W - 2.0f * L->margin) sheet_w = (float)W - 2.0f * L->margin;
        sheet_x = ((float)W - sheet_w) * 0.5f;
        view_y = 126.0f * u;
        view_bottom = (float)L->back_btn.y - 16.0f * u;
    }
    L->info_sheet.x = sheet_x;
    L->info_sheet.y = view_y;
    L->info_sheet.w = sheet_w;
    L->info_sheet.h = view_bottom - view_y;
    if (L->info_sheet.h < 100.0f) L->info_sheet.h = 100.0f;
    L->info_view = L->info_sheet;
    L->info_x = sheet_x;
    L->info_w = sheet_w;
}

/* ---- shared drawing helpers ------------------------------------------- */

static void paint_background(Gfx *g, int W, int H) {
    gfx_reset_clip(g);
    gfx_fill_vgrad(g, 0.0f, 0.0f, (float)W, (float)H, C_BG_TOP, C_BG_BOT, 255);

    int portrait = (H * 100 > W * 116);
    float u = portrait ? fmin_((float)W / 1080.0f, (float)H / 2000.0f) : (float)H / 1080.0f;
    if (u < 0.2f) u = 0.2f;

    /* faint dotted grid */
    float spacing = 38.0f * u;
    float dot = fmax_(1.6f, 2.0f * u);
    for (float gy = spacing * 0.5f; gy < (float)H; gy += spacing) {
        for (float gx = spacing * 0.5f; gx < (float)W; gx += spacing) {
            gfx_fill_round(g, gx - dot * 0.5f, gy - dot * 0.5f, dot, dot, dot * 0.5f,
                           0xFFFFFFu, 15);
        }
    }
    /* oversized concentric rings, cropped by the top-right corner */
    float rcx = (float)W + 36.0f * u;
    float rcy = (float)H * 0.075f;
    gfx_ring(g, rcx, rcy, 390.0f * u, 1.4f * u, 0xFFFFFFu, 20);
    gfx_ring(g, rcx, rcy, 520.0f * u, 1.0f * u, 0xFFFFFFu, 11);
}

/* The backdrop never changes, so paint it once and copy it every frame. */
static uint32_t *g_bg;
static int g_bg_w, g_bg_h, g_bg_ready;

void ui_set_background_cache(uint32_t *pixels, int W, int H) {
    g_bg = pixels;
    g_bg_w = W;
    g_bg_h = H;
    g_bg_ready = 0;
}

void ui_render_background(Gfx *g, int W, int H) {
    if (!g_bg || W != g_bg_w || H != g_bg_h || g->stride != W) {
        paint_background(g, W, H);
        return;
    }
    if (!g_bg_ready) {
        Gfx cache;
        gfx_init(&cache, W, H, g_bg);
        paint_background(&cache, W, H);
        g_bg_ready = 1;
    }
    gfx_reset_clip(g);
    xmemcpy(g->px, g_bg, (size_t)W * (size_t)H * 4);
}

static void draw_pointer(Gfx *g, const UiState *s, const Layout *L) {
    if (!s->pointer_visible) return;
    float r = (L->portrait ? 11.0f : 9.0f) * L->u;
    if (s->pointer_down) r *= 0.82f;
    gfx_reset_clip(g);
    gfx_circle(g, s->pointer_x, s->pointer_y, r + 2.5f * L->u, 0x000000u, 110);
    gfx_circle(g, s->pointer_x, s->pointer_y, r, 0xFAFAFAu, 235);
    gfx_circle(g, s->pointer_x, s->pointer_y, r * 0.42f, 0x0A0A0Au, 255);
}

void ui_draw_pointer(Gfx *g, const UiState *s, const Layout *L) {
    draw_pointer(g, s, L);
}

/* ---- icons ------------------------------------------------------------- */

static float mask_sample(const uint8_t *mask, float sx, float sy) {
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    if (sx > (float)(ICON_MASK_SIZE - 1)) sx = (float)(ICON_MASK_SIZE - 1);
    if (sy > (float)(ICON_MASK_SIZE - 1)) sy = (float)(ICON_MASK_SIZE - 1);
    int x0 = (int)sx, y0 = (int)sy;
    int x1 = x0 + 1 < ICON_MASK_SIZE ? x0 + 1 : x0;
    int y1 = y0 + 1 < ICON_MASK_SIZE ? y0 + 1 : y0;
    float fx = sx - (float)x0, fy = sy - (float)y0;
    float a00 = mask[y0 * ICON_MASK_SIZE + x0], a10 = mask[y0 * ICON_MASK_SIZE + x1];
    float a01 = mask[y1 * ICON_MASK_SIZE + x0], a11 = mask[y1 * ICON_MASK_SIZE + x1];
    return (a00 * (1 - fx) + a10 * fx) * (1 - fy) + (a01 * (1 - fx) + a11 * fx) * fy;
}

void draw_icon(Gfx *g, IconId icon, float cx, float cy, float box, uint32_t rgb,
                      uint32_t alpha) {
    const uint8_t *mask = icon_mask(icon);
    if (mask) {
        int n = (int)(box + 0.5f);
        if (n < 1) return;
        float ox = cx - (float)n * 0.5f, oy = cy - (float)n * 0.5f;
        for (int y = 0; y < n; y++) {
            float sy = ((float)y + 0.5f) * (float)ICON_MASK_SIZE / (float)n - 0.5f;
            for (int x = 0; x < n; x++) {
                float sx = ((float)x + 0.5f) * (float)ICON_MASK_SIZE / (float)n - 0.5f;
                float cov = mask_sample(mask, sx, sy);
                if (cov <= 0.5f) continue;
                uint32_t a = (uint32_t)(cov * (float)alpha / 255.0f + 0.5f);
                gfx_blend_px(g, (int)(ox + 0.5f) + x, (int)(oy + 0.5f) + y, rgb, a);
            }
        }
        return;
    }
    float s = box;
    float th = s * 0.085f;
    switch (icon) {
    case ICON_QUESTION: {
        float ts = s * 1.02f / (float)font_title.line_height;
        float lh = (float)font_title.line_height * ts;
        text_draw_centered(g, &font_title, cx, cy - lh * 0.5f, "?", ts, rgb, alpha, 0.0f);
        break;
    }
    case ICON_INFO: {
        float r = s * 0.44f;
        gfx_ring(g, cx, cy, r, th, rgb, alpha);
        gfx_circle(g, cx, cy - r * 0.42f, r * 0.125f, rgb, alpha);
        gfx_capsule(g, cx, cy - r * 0.12f, cx, cy + r * 0.48f, r * 0.24f, rgb, alpha);
        break;
    }
    case ICON_EXIT: {
        float lx = cx - s * 0.34f, tx = cx - s * 0.02f;
        float ty = cy - s * 0.42f, by = cy + s * 0.42f;
        gfx_capsule(g, lx, ty, tx, ty, th, rgb, alpha);
        gfx_capsule(g, lx, ty, lx, by, th, rgb, alpha);
        gfx_capsule(g, lx, by, tx, by, th, rgb, alpha);
        gfx_capsule(g, cx - s * 0.22f, cy, cx + s * 0.40f, cy, th, rgb, alpha);
        gfx_capsule(g, cx + s * 0.16f, cy - s * 0.21f, cx + s * 0.40f, cy, th, rgb, alpha);
        gfx_capsule(g, cx + s * 0.16f, cy + s * 0.21f, cx + s * 0.40f, cy, th, rgb, alpha);
        break;
    }
    case ICON_MORE: {
        float r = s * 0.095f;
        float off = s * 0.30f;
        gfx_circle(g, cx - off, cy, r, rgb, alpha);
        gfx_circle(g, cx, cy, r, rgb, alpha);
        gfx_circle(g, cx + off, cy, r, rgb, alpha);
        break;
    }
    case ICON_SETTINGS: { /* six-tooth gear; no background colour needed */
        static const float dx[6] = {1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f};
        static const float dy[6] = {0.0f, 0.866f, 0.866f, 0.0f, -0.866f, -0.866f};
        for (int i = 0; i < 6; i++)
            gfx_capsule(g, cx + dx[i] * s * 0.30f, cy + dy[i] * s * 0.30f,
                        cx + dx[i] * s * 0.40f, cy + dy[i] * s * 0.40f, s * 0.19f, rgb, alpha);
        gfx_ring(g, cx, cy, s * 0.235f, s * 0.17f, rgb, alpha);
        break;
    }
    case ICON_SAVE: { /* diskette */
        float h = s * 0.40f, t = s * 0.09f;
        gfx_stroke_round(g, cx - h, cy - h, h * 2.0f, h * 2.0f, s * 0.10f, t, rgb, alpha);
        gfx_fill(g, cx - s * 0.20f, cy - h, s * 0.36f, s * 0.26f, rgb, alpha);
        gfx_stroke_round(g, cx - s * 0.24f, cy + s * 0.04f, s * 0.48f, h - s * 0.04f, s * 0.04f,
                         t * 0.8f, rgb, alpha);
        break;
    }
    default:
        break;
    }
}

static void draw_info_button(Gfx *g, const Layout *L, const UiState *s) {
    uint32_t rgb = s->info_press > 0.45f ? 0x8C8C8CU : C_INK;
    draw_icon(g, ICON_INFO, L->info_cx, L->info_cy, L->info_r * 2.4f, rgb, 255);
}

static void button_face(Gfx *g, const Layout *L, float x, float y, float w, float h,
                        IconId icon, const char *label, uint32_t a) {
    float u = L->u;
    float scale = 0.8f * (h / (90.0f * u)) * u, box = h * 0.46f;
    float tw = text_width(&font_ui, label, scale, 0.0f);
    float tx = x + (w - tw - box - 18.0f * u) * 0.5f;
    draw_icon(g, icon, tx + box * 0.5f, y + h * 0.5f, box, C_INK, a);
    text_draw(g, &font_ui, tx + box + 18.0f * u, y + (h - (float)font_ui.line_height * scale) * 0.5f,
              label, scale, C_INK, a, 0.0f);
}

/* Two buttons sharing one highlight, which slides from one to the other. */
void ui_draw_button_pair(Gfx *g, const Layout *L, XRect r0, XRect r1, IconId i0, const char *l0,
                         IconId i1, const char *l1, float m0, float m1, float dx0, float dx1,
                         uint32_t a0, uint32_t a1) {
    float u = L->u, h = (float)r0.h;
    float x0 = (float)r0.x + dx0, x1 = (float)r1.x + dx1;
    gfx_fill_round(g, x0, (float)r0.y, (float)r0.w, h, h * 0.5f, C_CARD, a0);
    gfx_stroke_round(g, x0, (float)r0.y, (float)r0.w, h, h * 0.5f, fmax_(1.2f, 1.2f * u), C_BORDER, a0);
    gfx_fill_round(g, x1, (float)r1.y, (float)r1.w, h, h * 0.5f, C_CARD, a1);
    gfx_stroke_round(g, x1, (float)r1.y, (float)r1.w, h, h * 0.5f, fmax_(1.2f, 1.2f * u), C_BORDER, a1);
    float sum = m0 + m1;
    if (sum > 0.001f) {
        float t = ui_clamp01(m1 / sum), x = x0 + (x1 - x0) * t;
        uint32_t a = (uint32_t)(ui_clamp01(sum) * (float)(a0 < a1 ? a0 : a1));
        gfx_fill_round(g, x, (float)r0.y, (float)r0.w, h, h * 0.5f, C_CARD_SEL, a);
        gfx_stroke_round(g, x, (float)r0.y, (float)r0.w, h, h * 0.5f, 2.4f * fmax_(0.8f, u), C_INK, a);
    }
    button_face(g, L, x0, (float)r0.y, (float)r0.w, h, i0, l0, a0);
    button_face(g, L, x1, (float)r1.y, (float)r1.w, h, i1, l1, a1);
}

static void draw_menu_button(Gfx *g, const Layout *L, XRect r, IconId icon,
                             const char *label, float motion) {
    float u = L->u, x = (float)r.x, y = (float)r.y, w = (float)r.w, h = (float)r.h;
    float m = ui_clamp01(motion);
    uint32_t fill = xlerp_rgb(C_CARD, C_CARD_SEL, m);
    uint32_t border = xlerp_rgb(C_BORDER, C_INK, m);
    float th = (1.2f + 1.2f * m) * u;
    gfx_fill_round(g, x, y, w, h, h * 0.5f, fill, 255);
    gfx_stroke_round(g, x, y, w, h, h * 0.5f, fmax_(1.2f, th), border, 255);
    float scale = 0.8f * (h / (90.0f * u)) * u, box = h * 0.46f;
    float tw = text_width(&font_ui, label, scale, 0.0f);
    float tx = x + (w - tw - box - 18.0f * u) * 0.5f;
    draw_icon(g, icon, tx + box * 0.5f, y + h * 0.5f, box, C_INK, 255);
    text_draw(g, &font_ui, tx + box + 18.0f * u, y + (h - (float)font_ui.line_height * scale) * 0.5f,
              label, scale, C_INK, 255, 0.0f);
}

static void draw_bottom_buttons(Gfx *g, const Layout *L, const UiState *s) {
    if (s->power_menu) return;
    ui_draw_button_pair(g, L, L->power_btn, L->settings_btn, ICON_POWER, "Power Options",
                        ICON_SETTINGS, "Settings", s->power_motion, s->settings_motion, 0.0f, 0.0f,
                        255, 255);
}

/* ---- boot menu --------------------------------------------------------- */

static void draw_rows(Gfx *g, const Layout *L, const UiState *s) {
    const BootConfig *cfg = s->cfg;
    /* in Power Options the last entry (Back) is a bottom button, not a row */
    int count = cfg->entry_count - (s->power_menu ? 1 : 0);
    if (count <= 0) return;
    float u = L->u;
    float x = L->list_x, w = L->list_w, rh = L->row_h, stride = L->row_stride;
    int top_slot = (int)s->scroll;
    float ent = ui_clamp01(s->entrance);

    gfx_set_clip(g, (int)x - 2, (int)L->list_y - 2, (int)w + 4, (int)L->list_h + 4);

    /* base cards (slide in from the right, staggered) */
    for (int i = 0; i < count; i++) {
        float y = L->list_y + ((float)i - s->scroll) * stride;
        if (y + rh < L->list_y - 4.0f || y > L->list_y + L->list_h + 4.0f) continue;
        int slot = i - top_slot;
        if (slot < 0) slot = 0;
        if (slot > 9) slot = 9;
        float p = clamp_((ent - (float)slot * 0.04f) / 0.64f, 0.0f, 1.0f);
        float dx = (1.0f - ui_ease_out_cubic(p)) * (w * 0.40f + 56.0f * u);
        gfx_fill_round(g, x + dx, y, w, rh, L->row_radius, C_CARD, 255);
        gfx_stroke_round(g, x + dx, y, w, rh, L->row_radius, fmax_(1.1f, 1.2f * u), C_BORDER, 255);
    }

    /* Same motion as Settings: the chrome slides between rows and fades out
     * on the last one when a bottom button takes focus. */
    float on_list = ui_clamp01((float)count - s->sel_motion);
    float sy = L->list_y + (fmin_(s->sel_motion, (float)(count - 1)) - s->scroll) * stride;
    uint32_t chrome_a = (uint32_t)(on_list * 255.0f + 0.5f);
    gfx_fill_round(g, x, sy, w, rh, L->row_radius, C_CARD_SEL, chrome_a);
    gfx_stroke_round(g, x, sy, w, rh, L->row_radius, 2.4f * fmax_(0.8f, u), C_INK, chrome_a);

    float icon_box = L->portrait ? 60.0f * u : 46.0f * u;
    float name_scale = L->portrait ? 1.0f * u : 0.80f * u;
    float name_x_off = L->row_pad + icon_box + (L->portrait ? 24.0f * u : 18.0f * u);
    float check_r = L->portrait ? 22.0f * u : 16.0f * u;
    float check_cx = x + w - (L->portrait ? 52.0f * u : 40.0f * u);
    float name_lh = (float)font_ui.line_height * name_scale;

    for (int i = 0; i < count; i++) {
        float y = L->list_y + ((float)i - s->scroll) * stride;
        if (y + rh < L->list_y - 4.0f || y > L->list_y + L->list_h + 4.0f) continue;
        int slot = i - top_slot;
        if (slot < 0) slot = 0;
        if (slot > 9) slot = 9;
        float p = clamp_((ent - (float)slot * 0.04f) / 0.64f, 0.0f, 1.0f);
        float dx = (1.0f - ui_ease_out_cubic(p)) * (w * 0.40f + 56.0f * u);
        float row_a = ui_smoothstep(clamp_(p * 2.4f, 0.0f, 1.0f));
        float hi = clamp_(1.0f - fabs_((float)i - s->sel_motion), 0.0f, 1.0f);
        uint32_t txt = xlerp_rgb(0xD4D4D4u, 0xFFFFFFu, hi);
        uint32_t icon_a = (uint32_t)((0.84f + 0.16f * hi) * 255.0f * row_a + 0.5f);
        uint32_t txt_a = (uint32_t)(255.0f * row_a + 0.5f);
        const BootEntry *e = &cfg->entries[i];
        draw_icon(g, e->icon, x + dx + L->row_pad + icon_box * 0.5f, y + rh * 0.5f, icon_box,
                  C_INK, icon_a);
        float ty = y + (rh - name_lh) * 0.5f;
        float tx = x + dx + name_x_off;
        float avail = (x + w - (check_r * 2.0f + 34.0f * u)) - tx;
        if (avail < 40.0f) avail = 40.0f;
        text_draw_truncated(g, &font_ui, tx, ty, avail, e->name, name_scale, txt, txt_a, 0.0f);
    }

    /* checkmark travels with the selection chrome */
    if (sy + rh > L->list_y - 4.0f && sy < L->list_y + L->list_h + 4.0f) {
        float cy = sy + rh * 0.5f;
        gfx_circle(g, check_cx, cy, check_r, C_INK, chrome_a);
        float k = check_r / 22.0f;
        uint32_t c = C_BLACK;
        gfx_capsule(g, check_cx - 8.5f * k, cy + 0.5f * k, check_cx - 2.5f * k, cy + 6.5f * k,
                    4.6f * k, c, chrome_a);
        gfx_capsule(g, check_cx - 2.5f * k, cy + 6.5f * k, check_cx + 9.5f * k, cy - 6.5f * k,
                    4.6f * k, c, chrome_a);
    }

    /* scrollbar */
    if (count > L->visible_rows) {
        float track_h = L->list_h;
        float thumb_h = fmax_(44.0f * u, track_h * (float)L->visible_rows / (float)count);
        float max_scroll = (float)(count - L->visible_rows);
        float t = max_scroll > 0.0f ? clamp_(s->scroll / max_scroll, 0.0f, 1.0f) : 0.0f;
        float ty = L->list_y + t * (track_h - thumb_h);
        float tx = x + w + 14.0f * u;
        gfx_fill_round(g, tx, L->list_y, 4.0f * u, track_h, 2.0f * u, 0xFFFFFFu, 26);
        gfx_fill_round(g, tx, ty, 4.0f * u, thumb_h, 2.0f * u, 0xFFFFFFu, 150);
    }
    gfx_reset_clip(g);
}

/* Countdown bar (only while auto-boot is running) and the product name. */
static void draw_footer(Gfx *g, const Layout *L, const UiState *s) {
    float u = L->u;
    if (s->timeout_running && s->timeout_total > 0) {
        float frac = clamp_(s->timeout_remaining / (float)s->timeout_total, 0.0f, 1.0f);
        char text[24];
        int secs = (int)(s->timeout_remaining + 0.999f);
        xsnprintf(text, sizeof(text), "Booting in %d", secs < 0 ? 0 : secs);
        text_draw_centered(g, &font_body, (float)L->W * 0.5f, L->progress_y - 52.0f * u, text, u,
                           0xDADADAu, 255, 0.0f);
        float h = L->progress_h;
        gfx_fill_round(g, L->list_x, L->progress_y, L->list_w, h, h * 0.5f, 0xFFFFFFu, 26);
        if (frac > 0.001f)
            gfx_fill_round(g, L->list_x, L->progress_y, fmax_(h, L->list_w * frac), h, h * 0.5f,
                           C_INK, 245);
    }
    text_draw_centered(g, &font_body, (float)L->W * 0.5f, L->footer_y, "Ximi's Bootloader", 0.9f * u,
                       0x8A8A8Au, 255, 0.0f);
}

void ui_render_menu(Gfx *g, const UiState *s) {
    Layout L;
    ui_layout(s->W, s->H, &L);
    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        crashdump_render(g, s, &L, NULL);
        draw_pointer(g, s, &L);
        return;
    }
    ui_render_background(g, s->W, s->H);

    {
        const char *title = s->power_menu ? "Power Options" : "Please Select Boot Entry";
        float scale = (L.portrait ? 0.85f : 0.75f) * L.u;
        float w = text_width(&font_title, title, scale, 0.0f);
        if (w > L.list_w) scale *= L.list_w / w;
        text_draw_centered(g, &font_title, L.title_x, L.title_y, title, scale, C_INK, 255, 0.0f);
    }
    draw_rows(g, &L, s);
    draw_bottom_buttons(g, &L, s);
    draw_footer(g, &L, s);
    if (s->power_menu)
        draw_menu_button(g, &L, L.back_btn, ICON_EXIT, "Back",
                         ui_clamp01(s->sel_motion - (float)(s->cfg->entry_count - 2)));
    else
        draw_info_button(g, &L, s);
    draw_pointer(g, s, &L);
}

int ui_menu_hit(const UiState *s, float x, float y) {
    Layout L;
    ui_layout(s->W, s->H, &L);
    int rows = s->cfg->entry_count - (s->power_menu ? 1 : 0);
    if (s->power_menu && x >= L.back_btn.x && x <= L.back_btn.x + L.back_btn.w &&
        y >= L.back_btn.y && y <= L.back_btn.y + L.back_btn.h)
        return rows;
    if (!s->power_menu && x >= L.info_btn.x && x <= L.info_btn.x + L.info_btn.w && y >= L.info_btn.y &&
        y <= L.info_btn.y + L.info_btn.h)
        return UI_HIT_INFO;
    if (!s->power_menu && x >= L.power_btn.x && x <= L.power_btn.x + L.power_btn.w &&
        y >= L.power_btn.y && y <= L.power_btn.y + L.power_btn.h)
        return UI_HIT_POWER;
    if (!s->power_menu && x >= L.settings_btn.x && x <= L.settings_btn.x + L.settings_btn.w &&
        y >= L.settings_btn.y && y <= L.settings_btn.y + L.settings_btn.h)
        return UI_HIT_SETTINGS;
    if (x >= L.list_x && x <= L.list_x + L.list_w && y >= L.list_y &&
        y <= L.list_y + L.list_h) {
        int idx = (int)((y - L.list_y) / L.row_stride + s->scroll);
        /* ignore clicks in the gap under a row */
        float off = (y - L.list_y) - ((float)idx - s->scroll) * L.row_stride;
        if (off > L.row_h) return UI_HIT_NONE;
        if (idx >= 0 && idx < rows) return idx;
    }
    return UI_HIT_NONE;
}

/* ---- introduction (Quake-style slide-in) ------------------------------- */

/* ---- information page -------------------------------------------------- */

typedef struct {
    Gfx *g;
    const Layout *L;
    const UiState *s;
    float ox;       /* sheet x in content coordinates */
    float base_ox;  /* sheet x before per-card slide offset */
    float oy;       /* current y */
    float w;        /* sheet width */
    float scroll;
    float view_y;
    float u;
    int draw;
    float card_top[8];
    float card_bottom[8];
    float card_dx[8];
    int card_count;
    int card_idx;
    uint32_t alpha; /* per-card content alpha, 0..255 */
} InfoCanvas;

static float info_y_screen(const InfoCanvas *c, float y) {
    return c->view_y + y - c->scroll;
}

static uint32_t info_alpha(const InfoCanvas *c, uint32_t a) {
    return (a * c->alpha) / 255u;
}

static float info_card_slide(const UiState *s, int slot, float w, float u) {
    float ent = ui_clamp01(s->entrance);
    float p = clamp_((ent - (float)slot * 0.04f) / 0.64f, 0.0f, 1.0f);
    return (1.0f - ui_ease_out_cubic(p)) * (w * 0.40f + 56.0f * u);
}

static void info_card_begin(InfoCanvas *c) {
    if (!c->draw) return;
    int i = c->card_idx < 8 ? c->card_idx : 7;
    float ent = ui_clamp01(c->s->entrance);
    float p = clamp_((ent - (float)i * 0.04f) / 0.64f, 0.0f, 1.0f);
    c->ox = c->base_ox + c->card_dx[i];
    c->alpha = (uint32_t)(ui_smoothstep(clamp_(p * 2.4f, 0.0f, 1.0f)) * 255.0f + 0.5f);
    c->card_idx++;
}

static void ic_fill_round(InfoCanvas *c, float x, float y, float w, float h, float r, uint32_t rgb, uint32_t a) {
    if (c->draw) gfx_fill_round(c->g, c->ox + x, info_y_screen(c, y), w, h, r, rgb, info_alpha(c, a));
}
static void ic_stroke_round(InfoCanvas *c, float x, float y, float w, float h, float r, float th, uint32_t rgb, uint32_t a) {
    if (c->draw) gfx_stroke_round(c->g, c->ox + x, info_y_screen(c, y), w, h, r, th, rgb, info_alpha(c, a));
}
static void ic_fill(InfoCanvas *c, float x, float y, float w, float h, uint32_t rgb, uint32_t a) {
    if (c->draw) gfx_fill(c->g, c->ox + x, info_y_screen(c, y), w, h, rgb, info_alpha(c, a));
}
static void ic_text(InfoCanvas *c, const BitmapFont *f, float x, float y, const char *t, float scale,
                    uint32_t rgb, uint32_t a, float tracking) {
    if (c->draw) text_draw(c->g, f, c->ox + x, info_y_screen(c, y), t, scale, rgb, info_alpha(c, a), tracking);
}
static void ic_text_right(InfoCanvas *c, const BitmapFont *f, float right_x, float y, const char *t,
                          float scale, uint32_t rgb, uint32_t a, float tracking) {
    if (c->draw) text_draw_right(c->g, f, c->ox + right_x, info_y_screen(c, y), t, scale, rgb,
                                 info_alpha(c, a), tracking);
}
static float ic_text_wrap(InfoCanvas *c, const BitmapFont *f, float x, float y, float w, const char *t,
                          float scale, uint32_t rgb, uint32_t a, float tracking, float line_adv, int max_lines) {
    int lines = text_wrap_count(f, t, scale, w, tracking);
    if (max_lines > 0 && lines > max_lines) lines = max_lines;
    if (c->draw) {
        text_draw_wrapped(c->g, f, c->ox + x, info_y_screen(c, y), w, t, scale, rgb,
                          info_alpha(c, a), tracking, line_adv, max_lines);
    }
    return (float)lines * line_adv;
}
static void ic_icon(InfoCanvas *c, IconId icon, float cx, float cy, float box, uint32_t rgb, uint32_t a) {
    if (c->draw) draw_icon(c->g, icon, c->ox + cx, info_y_screen(c, cy), box, rgb, info_alpha(c, a));
}
static float card_begin(InfoCanvas *c, float y, float *card_h_out) {
    (void)card_h_out;
    return y + 30.0f * c->u;
}
static void card_end(InfoCanvas *c, float y_top, float y_bottom) {
    /* Card backgrounds must be painted before any content, so the layout
     * pass only records the rectangle and the draw pass skips it. */
    if (c->draw) return;
    if (c->card_count < 8) {
        c->card_top[c->card_count] = y_top;
        c->card_bottom[c->card_count] = y_bottom;
        c->card_count++;
    }
}

static void card_header(InfoCanvas *c, float x, float y, const char *label, const char *right) {
    float u = c->u;
    if (c->draw) {
        text_draw(c->g, &font_mono, c->ox + x, info_y_screen(c, y), label, 0.78f * u, 0x8A8A8Au,
                  info_alpha(c, 255), 2.4f);
        if (right) {
            text_draw_right(c->g, &font_mono, c->ox + x + (c->w - x * 2.0f), info_y_screen(c, y), right,
                            0.78f * u, 0x747474u, info_alpha(c, 255), 1.0f);
        }
    }
}

/* key/value row inside a card. Returns the y coordinate just below the row. */
static float info_kv(InfoCanvas *c, float x, float y, float w, const char *label, const char *value,
                     int mono, int value_dim, uint32_t value_col) {
    float u = c->u;
    float label_w = 132.0f * u;
    float vx = x + label_w;
    float vw = w - label_w;
    float label_scale = 0.74f * u;
    float val_scale = (mono ? 0.86f : 0.90f) * u;
    float line_adv = (mono ? 33.0f : 41.0f) * u;
    const BitmapFont *vf = mono ? &font_mono : &font_body;
    float vh = ic_text_wrap(c, vf, vx, y, vw, value, val_scale, value_dim ? 0x646464u : value_col, 255,
                            0.1f * u, line_adv, 0);
    if (c->draw) {
        text_draw(c->g, &font_mono, c->ox + x, info_y_screen(c, y + 4.0f * u), label, label_scale, 0x6C6C6Cu,
                  info_alpha(c, 255), 1.8f);
    }
    (void)label_scale;
    return y + vh;
}

static float info_separator(InfoCanvas *c, float x, float y, float w) {
    ic_fill(c, x, y, w, 1.0f * c->u, 0xFFFFFFu, 22);
    return y + 22.0f * c->u;
}

static float info_build(InfoCanvas *c) {
    const Layout *L = c->L;
    const UiState *s = c->s;
    const BootConfig *cfg = s->cfg;
    float u = c->u;
    float pad = 34.0f * u;
    float inner_x = pad;
    float inner_w = c->w - pad * 2.0f;
    float y = 4.0f * u;

    /* page heading */
    ic_text(c, &font_mono, 4.0f * u, y, "SYSTEM / INFORMATION", 0.78f * u, C_DIM, 255, 2.8f);
    y += 26.0f * u;
    y += (float)font_title.line_height * 0.86f * u;
    // Draw title at the top of its line box, before measuring the advance.
    /* (ic_text is placed using the pre-advance y) */
    ic_text(c, &font_title, -3.0f * u, y - (float)font_title.line_height * 0.86f * u, "Information",
            0.86f * u, C_INK, 255, -0.8f);
    y += 2.0f * u;
    y += ic_text_wrap(c, &font_body, 4.0f * u, y, c->w - 8.0f * u,
                      "Boot settings, firmware and the selected entry at a glance.", 0.88f * u,
                      0xA6A6A6u, 255, 0.0f, 42.0f * u, 0);
    y += 26.0f * u;

    /* ---------- selected entry ---------- */
    {
        info_card_begin(c);
        float top = y;
        float yy = y + pad;
        char idx[32];
        xsnprintf(idx, sizeof(idx), "%02d / %02d", s->selected + 1, cfg->entry_count);
        card_header(c, inner_x, yy, "SELECTED ENTRY", idx);
        yy += 38.0f * u;
        const BootEntry *e = &cfg->entries[s->selected];
        float tile = 88.0f * u;
        ic_fill_round(c, inner_x, yy, tile, tile, 22.0f * u, 0x151515u, 255);
        ic_stroke_round(c, inner_x, yy, tile, tile, 22.0f * u, 1.2f * u, 0x2C2C2Cu, 255);
        ic_icon(c, e->icon, inner_x + tile * 0.5f, yy + tile * 0.5f, 62.0f * u, C_INK, 255);
        float name_x = inner_x + tile + 24.0f * u;
        float name_w = inner_w - tile - 24.0f * u;
        float name_scale = 0.98f * u;
        float name_adv = 45.0f * u;
        int name_lines = text_wrap_count(&font_ui, e->name, name_scale, name_w, 0.0f);
        if (name_lines > 3) name_lines = 3;
        float name_h = (float)name_lines * name_adv;
        float name_y = yy + (tile - name_h) * 0.5f + 2.0f * u;
        ic_text_wrap(c, &font_ui, name_x, name_y, name_w, e->name, name_scale, C_INK, 255, 0.0f, name_adv, 3);
        yy += fmax_(tile, name_h) + 24.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        yy = info_kv(c, inner_x, yy, inner_w, "PATH", e->path, 1, 0, C_SOFT);
        yy += 14.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        if (e->cmdline[0]) {
            yy = info_kv(c, inner_x, yy, inner_w, "CMDLINE", e->cmdline, 1, 0, C_SOFT);
        } else {
            yy = info_kv(c, inner_x, yy, inner_w, "CMDLINE", "none", 1, 1, 0x646464u);
        }
        yy += 14.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        char icon_desc[96];
        xsnprintf(icon_desc, sizeof(icon_desc), "%s  /  UEFI application (.efi)", icon_name(e->icon));
        yy = info_kv(c, inner_x, yy, inner_w, "TYPE", icon_desc, 0, 0, 0xB8B8B8u);
        yy += pad - 6.0f * u;
        card_end(c, top, yy);
        y = yy + 20.0f * u;
    }

    /* ---------- firmware & display ---------- */
    {
        info_card_begin(c);
        float top = y;
        float yy = y + pad;
        card_header(c, inner_x, yy, "FIRMWARE & DISPLAY", 0);
        yy += 38.0f * u;
        yy = info_kv(c, inner_x, yy, inner_w, "FIRMWARE", s->fw_vendor[0] ? s->fw_vendor : "UEFI firmware", 0,
                     0, 0xB8B8B8u);
        yy += 16.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        yy = info_kv(c, inner_x, yy, inner_w, "REVISION", s->fw_revision[0] ? s->fw_revision : "unknown", 1,
                     0, C_SOFT);
        yy += 16.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        yy = info_kv(c, inner_x, yy, inner_w, "DISPLAY", s->display[0] ? s->display : "GOP frame buffer", 0,
                     0, 0xB8B8B8u);
        yy += 16.0f * u;
        yy = info_separator(c, inner_x, yy, inner_w);
        char ent[64], warn[64];
        xsnprintf(ent, sizeof(ent), "%d loaded UEFI %s", cfg->entry_count,
                  cfg->entry_count == 1 ? "entry" : "entries");
        xsnprintf(warn, sizeof(warn), "%d configuration %s", cfg->issue_count,
                  cfg->issue_count == 1 ? "warning" : "warnings");
        yy = info_kv(c, inner_x, yy, inner_w, "ENTRIES", ent, 0, 0, 0xB8B8B8u);
        yy += 16.0f * u;
        yy = info_kv(c, inner_x, yy, inner_w, "NOTICES", warn, 0, cfg->issue_count == 0, 0xCFCFCFu);
        yy += pad - 6.0f * u;
        card_end(c, top, yy);
        y = yy + 20.0f * u;
    }

    /* ---------- controls ---------- */
    {
        info_card_begin(c);
        float top = y;
        float yy = y + pad;
        card_header(c, inner_x, yy, "CONTROLS", 0);
        yy += 40.0f * u;
        static const char *keys[5] = {"UP / DOWN", "ENTER", "I / F1", "ESC", "TOUCH"};
        static const char *descs[5] = {
            "Move the selection, or scroll this page",
            "Boot the selected entry",
            "Open this Information page (or press power twice)",
            "Close this page, or cancel the auto-boot timer",
            "Tap an entry to boot it, or tap Back",
        };
        float key_col = 166.0f * u;
        for (int i = 0; i < 5; i++) {
            float kw = text_width(&font_mono, keys[i], 0.74f * u, 1.0f) + 28.0f * u;
            ic_stroke_round(c, inner_x, yy, kw, 34.0f * u, 17.0f * u, 1.3f * u, 0x424242u, 255);
            ic_text(c, &font_mono, inner_x + 14.0f * u, yy + 5.0f * u, keys[i], 0.74f * u, 0xE2E2E2u, 255, 1.0f);
            ic_text(c, &font_body, inner_x + key_col, yy + 1.0f * u, descs[i], 0.86f * u, 0xB0B0B0u, 255, 0.0f);
            yy += 50.0f * u;
        }
        yy += pad - 14.0f * u;
        card_end(c, top, yy);
        y = yy + 20.0f * u;
    }

    /* ---------- notices ---------- */
    {
        info_card_begin(c);
        float top = y;
        float yy = y + pad;
        card_header(c, inner_x, yy, "NOTICES", 0);
        yy += 38.0f * u;
        if (cfg->issue_count == 0) {
            yy += ic_text_wrap(c, &font_body, inner_x, yy, inner_w,
                               "No configuration warnings. Everything parsed cleanly.", 0.88f * u,
                               0x7C7C7Cu, 255, 0.0f, 40.0f * u, 0);
        } else {
            for (int i = 0; i < cfg->issue_count; i++) {
                if (c->draw) {
                    gfx_capsule(c->g, c->ox + inner_x + 2.0f * u, info_y_screen(c, yy + 18.0f * u),
                                c->ox + inner_x + 14.0f * u, info_y_screen(c, yy + 18.0f * u), 2.4f * u,
                                0xCFCFCFu, info_alpha(c, 255));
                }
                float h = ic_text_wrap(c, &font_body, inner_x + 30.0f * u, yy, inner_w - 30.0f * u,
                                       cfg->issues[i], 0.86f * u, 0xB8B8B8u, 255, 0.0f, 39.0f * u, 0);
                yy += h + 12.0f * u;
            }
            yy -= 12.0f * u;
        }
        yy += pad - 4.0f * u;
        card_end(c, top, yy);
        y = yy + 30.0f * u;
    }
    return y;
}

float ui_info_total_height(const UiState *s) {
    Layout L;
    ui_layout(s->W, s->H, &L);
    InfoCanvas c;
    xmemset(&c, 0, sizeof(c));
    c.L = &L;
    c.s = s;
    c.ox = 0.0f;
    c.w = L.info_w;
    c.u = L.u;
    c.draw = 0;
    return info_build(&c);
}

float ui_info_max_scroll(const UiState *s) {
    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        Layout cl;
        Gfx none; /* empty surface: measure without drawing */
        ui_layout(s->W, s->H, &cl);
        gfx_init(&none, 0, 0, NULL);
        return crashdump_render_info(&none, s, &cl);
    }
    Layout L;
    ui_layout(s->W, s->H, &L);
    float total = ui_info_total_height(s);
    float maxs = total - (float)L.info_sheet.h;
    return maxs > 0.0f ? maxs : 0.0f;
}

void ui_render_info(Gfx *g, const UiState *s) {
    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        Layout cl;
        ui_layout(s->W, s->H, &cl);
        crashdump_render_info(g, s, &cl);
        draw_pointer(g, s, &cl);
        return;
    }
    Layout L;
    ui_layout(s->W, s->H, &L);
    ui_render_background(g, s->W, s->H);

    /* top bar */
    draw_menu_button(g, &L, L.back_btn, ICON_EXIT, "Back", s->back_press);
    float max_scroll = ui_info_max_scroll(s);
    float scroll = clamp_(s->info_scroll, 0.0f, max_scroll);

    /* scroll viewport: measure first, then paint card shells, then content */
    gfx_set_clip(g, (int)L.info_sheet.x, (int)L.info_sheet.y, (int)L.info_sheet.w, (int)L.info_sheet.h);
    InfoCanvas c;
    xmemset(&c, 0, sizeof(c));
    c.g = g;
    c.L = &L;
    c.s = s;
    c.ox = L.info_x;
    c.oy = 0.0f;
    c.w = L.info_w;
    c.scroll = scroll;
    c.view_y = L.info_sheet.y;
    c.u = L.u;
    c.draw = 0;
    c.alpha = 255;
    float total = info_build(&c);
    for (int i = 0; i < c.card_count; i++) {
        float top = L.info_sheet.y + c.card_top[i] - scroll;
        float h = c.card_bottom[i] - c.card_top[i];
        float dx = info_card_slide(s, i, L.info_w, L.u);
        c.card_dx[i] = dx;
        gfx_fill_round(g, L.info_x + dx, top, L.info_w, h, 28.0f * L.u, 0x0C0C0Cu, 255);
        gfx_stroke_round(g, L.info_x + dx, top, L.info_w, h, 28.0f * L.u, fmax_(1.2f, 1.2f * L.u),
                         C_BORDER, 255);
    }
    c.card_count = 0;
    c.card_idx = 0;
    c.base_ox = L.info_x;
    c.ox = L.info_x;
    c.draw = 1;
    info_build(&c);
    gfx_reset_clip(g);

    /* scrollbar */
    if (max_scroll > 0.5f) {
        float u = L.u;
        float track_x = (float)L.info_x + (float)L.info_w + 16.0f * u;
        if (track_x + 4.0f * u > (float)L.W) track_x = L.info_x + L.info_w - 10.0f * u;
        float view_h = L.info_sheet.h;
        float thumb_h = fmax_(48.0f * u, view_h * view_h / (total > 1.0f ? total : 1.0f));
        float t = scroll / max_scroll;
        float ty = L.info_sheet.y + t * (view_h - thumb_h);
        gfx_fill_round(g, track_x, L.info_sheet.y, 4.0f * u, view_h, 2.0f * u, 0xFFFFFFu, 22);
        gfx_fill_round(g, track_x, ty, 4.0f * u, thumb_h, 2.0f * u, 0xFFFFFFu, 150);
    }

    draw_pointer(g, s, &L);
}

int ui_info_hit_back(const UiState *s, float x, float y) {
    Layout L;
    ui_layout(s->W, s->H, &L);
    return x >= (float)L.back_btn.x && x <= (float)L.back_btn.x + (float)L.back_btn.w &&
           y >= (float)L.back_btn.y && y <= (float)L.back_btn.y + (float)L.back_btn.h;
}

/* ---- message / error screen ------------------------------------------- */

void ui_render_message(Gfx *g, const UiState *s, const char *title, const char *subtitle,
                       const char *lines[], int line_count, const char *hint, float t) {
    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        crashdump_render_message(g, s, title, subtitle, lines, line_count, hint);
        return;
    }
    Layout L;
    ui_layout(s->W, s->H, &L);
    ui_render_background(g, s->W, s->H);
    float u = L.u;

    float x = L.margin;
    float w = L.portrait ? L.list_w : fmin_((float)L.W - 2.0f * L.margin, 820.0f * L.u);
    if (!L.portrait) x = ((float)L.W - w) * 0.5f;
    float y = L.portrait ? (float)L.H * 0.215f : (float)L.H * 0.205f;

    float p1 = ui_ease_out_cubic(clamp_(t / 0.40f, 0.0f, 1.0f));
    float p2 = ui_ease_out_cubic(clamp_((t - 0.07f) / 0.42f, 0.0f, 1.0f));

    text_draw(g, &font_mono, x + (1.0f - p1) * -(w * 0.35f), y, "XIMI'S BOOTLOADER  /  NOTICE", 0.78f * u,
              0x8A8A8Au, (uint32_t)(p1 * 255.0f), 2.6f);
    y += 32.0f * u;
    float title_scale = 0.88f * u;
    float title_lh = (float)font_title.line_height * title_scale;
    switch (s->W ? 0 : 0) { default: break; }
    text_draw(g, &font_title, x - 3.0f * u - (1.0f - p1) * (w * 0.55f), y, title, title_scale, C_INK, 255,
              -0.6f);
    y += title_lh + 16.0f * u;
    float dx_r = (1.0f - p2) * (w * 0.55f + 60.0f * u);
    if (subtitle && subtitle[0]) {
        float sh = text_draw_wrapped(g, &font_body, x + 2.0f * u + dx_r, y, w - 4.0f * u, subtitle, 0.94f * u,
                                     0xC4C4C4u, (uint32_t)(p2 * 255.0f), 0.0f, 44.0f * u, 0);
        y += sh + 26.0f * u;
    }
    if (p2 > 0.2f) gfx_fill(g, x + dx_r + 4.0f * u, y, w - 8.0f * u, 1.0f * u, 0xFFFFFFu,
                            (uint32_t)(30.0f * p2));
    y += 26.0f * u;
    float mono_scale = 0.86f * u;
    for (int i = 0; i < line_count; i++) {
        if (!lines[i]) continue;
        /* Wrap long error messages, but never let a message push the hint away. */
        float avail = w - 4.0f * u;
        int nlines = text_wrap_count(&font_mono, lines[i], mono_scale, avail, 0.1f);
        if (nlines > 4) nlines = 4;
        float max_chars = 0;
        (void)max_chars;
        float off = (1.0f - p2) * (w * 0.25f + (float)i * 18.0f * u) + dx_r * 0.4f;
        text_draw_wrapped(g, &font_mono, x + 2.0f * u + off, y, avail, lines[i], mono_scale, 0xB4B4B4u,
                          (uint32_t)(p2 * 255.0f), 0.1f, 36.0f * u, 4);
        y += (float)nlines * 36.0f * u + 10.0f * u;
    }

    if (hint && hint[0]) {
        float hs = 0.78f * u;
        float hw = text_width(&font_mono, hint, hs, 2.0f) + 56.0f * u;
        float hh = 64.0f * u;
        float hx = L.portrait ? ((float)L.W - hw) * 0.5f : x + (w - hw) * 0.5f;
        float hy = (float)L.H - (L.portrait ? 236.0f * u : 110.0f * u) - hh;
        if (hy < y + 20.0f * u) hy = y + 20.0f * u;
        gfx_stroke_round(g, hx, hy, hw, hh, hh * 0.5f, 1.5f * u, 0x3D3D3Du, 255);
        text_draw_centered(g, &font_mono, hx + hw * 0.5f, hy + (hh - (float)font_mono.line_height * hs) * 0.5f,
                           hint, hs, 0xE0E0E0u, 255, 2.0f);
    }

    draw_pointer(g, s, &L);
}

/* "Booting <name>..." screen shown once an entry has been chosen. */
void ui_render_booting(Gfx *g, const UiState *s, const BootEntry *entry, float t) {
    Layout L;
    ui_layout(s->W, s->H, &L);
    if (g_theme == XBL_THEME_XIMI_CRASHDUMP) {
        crashdump_render(g, s, &L, entry);
        return;
    }
    float u = L.u, cx = (float)s->W * 0.5f, cy = (float)s->H * 0.45f;
    float p = ui_ease_out_cubic(ui_clamp01(t / 0.30f));
    float rise = (1.0f - p) * 40.0f * u;
    uint32_t a = (uint32_t)(p * 255.0f);
    ui_render_background(g, s->W, s->H);
    draw_icon(g, entry->icon, cx, cy - 110.0f * u + rise, 180.0f * u, C_INK, a);

    char name[XBL_NAME_CAP], line[XBL_NAME_CAP + 16];
    text_normalize(entry->name, name, sizeof(name));
    xsnprintf(line, sizeof(line), "Booting %s", name);
    float scale = 0.8f * u;
    float w = text_width(&font_title, line, scale, 0.0f);
    float max = (float)s->W * 0.82f;
    if (w > max) {
        scale *= max / w;
        w = max;
    }
    /* Dots appear one by one; the text itself does not shift. */
    int dots = 1 + (int)(t / 0.18f);
    if (dots > 3) dots = 3;
    float x = cx - (w + text_width(&font_title, "...", scale, 0.0f)) * 0.5f;
    float y = cy + 40.0f * u + rise;
    text_draw(g, &font_title, x, y, line, scale, C_INK, a, 0.0f);
    text_draw(g, &font_title, x + w, y, &"..."[3 - dots], scale, C_INK, a, 0.0f);
}
