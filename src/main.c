/* Ximi's Bootloader - entry point and event loop */
#include "boot.h"
#include "ui.h"
#include "util.h"

#ifdef XIMI_FREESTANDING
int _fltused = 0; /* referenced by PE/COFF builds that use floating point */
#endif

/* Longest gap between the two presses of a power double press. */
#define DOUBLE_US 400000ULL

#define SCAN_UP 0x01
#define SCAN_DOWN 0x02
#define SCAN_HOME 0x05
#define SCAN_END 0x06
#define SCAN_PAGE_UP 0x09
#define SCAN_PAGE_DOWN 0x0A
#define SCAN_F1 0x0B
#define SCAN_ESC 0x17
#define SCAN_SUSPEND 0x102 /* power button on some phones */

enum { SCR_MENU, SCR_INFO, SCR_BOOT, SCR_MESSAGE };

typedef struct {
    Fw fw;
    UiState ui;
    Layout L;
    int screen;
    uint64_t screen_start;
    float scroll_target;
    int dirty;

    /* startup transition: firmware screen slides off the menu */
    uint32_t *left, *under;
    uint64_t wipe_start;
    int quit;
    int config_ok;
    uint64_t enter_at; /* pending Enter press, 0 = none */

    /* pointer gesture */
    int down_hit;
    int dragging;
    float down_y, last_y;

    /* message screen */
    const char *msg_title, *msg_subtitle, *msg_hint;
    char msg_err[192];
    char msg_detail[320];
} App;

static BootConfig g_cfg;
static BootConfig g_power; /* the Power Options submenu, shown like a boot menu */
static App g_app;

/* ---- helpers ----------------------------------------------------------- */

static float seconds_since(uint64_t start) {
    return (float)(fw_time_us() - start) / 1000000.0f;
}

static void set_screen(App *a, int screen) {
    a->screen = screen;
    a->screen_start = fw_time_us();
    a->dirty = 1;
    a->down_hit = UI_HIT_NONE;
    a->dragging = 0;
    a->enter_at = 0;
    a->ui.info_press = a->ui.back_press = 0.0f;
}

static void cancel_timeout(App *a) {
    if (a->ui.timeout_running) {
        a->ui.timeout_running = 0;
        a->dirty = 1;
    }
}

static float max_list_scroll(const App *a) {
    int m = a->ui.cfg->entry_count - a->L.visible_rows;
    return m > 0 ? (float)m : 0.0f;
}

static void select_entry(App *a, int idx) {
    int count = a->ui.cfg->entry_count;
    int n = count + (a->ui.power_menu ? 0 : 1); /* + the Power Options button */
    if (n <= 0) return;
    a->ui.selected = ((idx % n) + n) % n;
    a->dirty = 1;
    if (a->ui.selected >= count) return; /* the button does not scroll the list */
    if ((float)a->ui.selected < a->scroll_target) a->scroll_target = (float)a->ui.selected;
    if (a->ui.selected >= (int)a->scroll_target + a->L.visible_rows)
        a->scroll_target = (float)(a->ui.selected - a->L.visible_rows + 1);
    if (a->scroll_target > max_list_scroll(a)) a->scroll_target = max_list_scroll(a);
    a->dirty = 1;
}

static void scroll_info(App *a, float delta) {
    float max = ui_info_max_scroll(&a->ui);
    float v = a->ui.info_scroll + delta;
    if (v < 0.0f) v = 0.0f;
    if (v > max) v = max;
    a->ui.info_scroll = v;
    a->dirty = 1;
}

static void update_clock(App *a) {
    static const char *days[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *months[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    static const int off[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    EFI_TIME t;
    fw_get_time(&a->fw, &t);
    if (t.Month < 1 || t.Month > 12 || t.Day < 1) return;
    char clock[8];
    xsnprintf(clock, sizeof(clock), "%02d:%02d", t.Hour, t.Minute);
    if (xstrcmp(clock, a->ui.clock) == 0) return;
    int y = t.Year - (t.Month < 3 ? 1 : 0);
    int wd = (y + y / 4 - y / 100 + y / 400 + off[t.Month - 1] + t.Day) % 7;
    xstrlcpy(a->ui.clock, clock, sizeof(a->ui.clock));
    xsnprintf(a->ui.date, sizeof(a->ui.date), "%s %d %s", days[wd], t.Day, months[t.Month - 1]);
    a->dirty = 1;
}

static void update_display_info(App *a) {
    a->ui.W = a->fw.fb_w;
    a->ui.H = a->fw.fb_h;
    ui_layout(a->ui.W, a->ui.H, &a->L);
    xsnprintf(a->ui.display, sizeof(a->ui.display), "%d x %d  GOP framebuffer", a->ui.W, a->ui.H);
}

/* ---- startup transition ------------------------------------------------ */

static void wipe_end(App *a) {
    if (a->left) a->fw.bs->FreePool(a->left);
    if (a->under) a->fw.bs->FreePool(a->under);
    a->left = a->under = NULL;
    a->dirty = 1;
}

/* Grab what U-Boot / Silicium left on screen. Call before drawing anything. */
static void wipe_capture(App *a) {
    UINTN w = (UINTN)a->fw.fb_w, h = (UINTN)a->fw.fb_h;
    VOID *left = NULL, *under = NULL;
    if (!EFI_ERROR(a->fw.bs->AllocatePool(EfiLoaderData, w * h * 4, &left))) a->left = left;
    if (!EFI_ERROR(a->fw.bs->AllocatePool(EfiLoaderData, w * h * 4, &under))) a->under = under;
    if (!a->left || !a->under ||
        EFI_ERROR(a->fw.gop->Blt(a->fw.gop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)a->left,
                                 EfiBltVideoToBltBuffer, 0, 0, 0, 0, w, h, w * 4)))
        wipe_end(a); /* no animation, straight to the menu */
}

/* Put the leftovers, scrolled up, over the finished screen in the back buffer. */
static void wipe_compose(App *a) {
    size_t w = (size_t)a->fw.fb_w, h = (size_t)a->fw.fb_h;
    float p = a->wipe_start ? seconds_since(a->wipe_start) / UI_BOOT_DURATION : 0.0f;
    if (p >= 1.0f) {
        xmemcpy(a->fw.fb, a->under, w * h * 4);
        wipe_end(a);
        return;
    }
    size_t off = (size_t)(ui_clamp01(p) * (float)h), edge = (size_t)(4.0f * a->L.u) + 1;
    size_t keep = h - off;
    for (size_t y = 0; y < h; y++) {
        uint32_t *dst = a->fw.fb + y * w;
        if (y >= keep) xmemcpy(dst, a->under + y * w, w * 4);
        else if (off && y + edge >= keep)
            for (size_t x = 0; x < w; x++) dst[x] = 0xC8C8C8u;
        else xmemcpy(dst, a->left + (y + off) * w, w * 4);
    }
}

static void flush_input(App *a) {
    if (a->fw.conin) a->fw.conin->Reset(a->fw.conin, 0);
    fw_reset_pointer(&a->fw);
}

/* ---- ximi-crashdump intro --------------------------------------------- */

#define CRASH_FLASH_US 100000ULL  /* white blink */
#define CRASH_DELAY_US 5000000ULL /* blink to first crashdump line */
#define CRASH_DRAW_US 1200000ULL  /* top-to-bottom redraw */
#define CRASH_STEPS 48            /* coarse bands give the laggy redraw */

/* Returns 1 if a key or tap asked to skip the intro. */
static int intro_skipped(App *a) {
    EFI_INPUT_KEY key;
    if (fw_read_key(&a->fw, &key)) return 1;
    FwEvent ev[8];
    int n = fw_poll_pointer(&a->fw, ev, 8, 1.5f * a->L.u);
    for (int i = 0; i < n; i++)
        if (ev[i].kind == FW_EV_DOWN) return 1;
    return 0;
}

static void intro_fill(App *a, uint32_t rgb) {
    Gfx g;
    gfx_init(&g, a->fw.fb_w, a->fw.fb_h, a->fw.fb);
    gfx_clear(&g, rgb);
    fw_present(&a->fw, a->fw.fb, a->fw.fb_w, a->fw.fb_h);
}

static void crash_intro(App *a) {
    wipe_end(a); /* this theme replaces the slide transition */
    uint64_t start = fw_time_us();
    int skip = 0;
    intro_fill(a, 0xFFFFFFu);
    while (!skip && fw_time_us() - start < CRASH_FLASH_US) {
        skip = intro_skipped(a);
        a->fw.bs->Stall(4000);
    }
    intro_fill(a, 0x000000u);
    while (!skip && fw_time_us() - start < CRASH_DELAY_US) {
        skip = intro_skipped(a);
        a->fw.bs->Stall(4000);
    }
    start = fw_time_us();
    while (!skip) {
        uint64_t el = fw_time_us() - start;
        if (el >= CRASH_DRAW_US) break;
        int step = (int)(el * CRASH_STEPS / CRASH_DRAW_US) + 1;
        int y = a->fw.fb_h * step / CRASH_STEPS;
        Gfx g;
        gfx_init(&g, a->fw.fb_w, a->fw.fb_h, a->fw.fb);
        ui_render_menu(&g, &a->ui);
        gfx_fill(&g, 0.0f, (float)y, (float)a->fw.fb_w, (float)(a->fw.fb_h - y), 0x000000u, 255);
        fw_present(&a->fw, a->fw.fb, a->fw.fb_w, a->fw.fb_h);
        skip = intro_skipped(a);
        a->fw.bs->Stall(12000);
    }
    if (skip) {
        cancel_timeout(a);
        flush_input(a);
    }
    a->ui.entrance = 1.0f;
    a->dirty = 1;
}

/* ---- configuration and booting ---------------------------------------- */

static void show_message(App *a, const char *title, const char *subtitle, const char *hint) {
    a->msg_title = title;
    a->msg_subtitle = subtitle;
    a->msg_hint = hint;
    set_screen(a, SCR_MESSAGE);
}

static void load_config(App *a) {
    a->msg_detail[0] = '\0';
    int rc = fw_load_config(&a->fw, &g_cfg, a->msg_err, sizeof(a->msg_err));
    a->config_ok = rc == 0;
    ui_set_theme(a->config_ok ? g_cfg.theme : XBL_THEME_MONOCHROME);
    update_display_info(a); /* list geometry depends on the theme */
    a->ui.warnings = g_cfg.issue_count;
    if (!a->config_ok) {
        /* Show the first parser notice: it usually explains the failure. */
        if (g_cfg.issue_count > 0)
            xstrlcpy(a->msg_detail, g_cfg.issues[0], sizeof(a->msg_detail));
        show_message(a, rc == 2 ? "No boot entries" : "Configuration missing",
                     "Ximi's Bootloader needs its configuration files before it can show the boot menu.",
                     "R / TAP  RETRY    ESC  EXIT");
        return;
    }
    a->ui.selected = g_cfg.default_index;
    a->ui.sel_motion = (float)a->ui.selected;
    a->ui.scroll = a->scroll_target = 0.0f;
    select_entry(a, a->ui.selected);
    a->ui.scroll = a->scroll_target;
    a->ui.timeout_total = g_cfg.timeout_seconds;
    a->ui.timeout_remaining = (float)g_cfg.timeout_seconds;
    a->ui.timeout_running = g_cfg.timeout_seconds > 0;
    a->ui.entrance = 0.0f;
    set_screen(a, SCR_MENU);
}

static void show_list(App *a, const BootConfig *cfg, int power, int selected) {
    a->ui.cfg = cfg;
    a->ui.power_menu = power;
    a->ui.selected = selected;
    a->ui.sel_motion = (float)selected;
    a->ui.scroll = a->scroll_target = 0.0f;
    select_entry(a, selected);
    a->ui.scroll = a->scroll_target;
    a->ui.entrance = 0.0f;
    set_screen(a, SCR_MENU);
}

static void enter_power(App *a) {
    static const char *names[3] = {"Restart", "Shut Down", "Back"};
    static const IconId icons[3] = {ICON_REBOOT, ICON_POWER, ICON_EXIT};
    for (int i = 0; i < 3; i++) {
        xstrlcpy(g_power.entries[i].name, names[i], sizeof(g_power.entries[i].name));
        g_power.entries[i].icon = icons[i];
    }
    g_power.entry_count = 3;
    show_list(a, &g_power, 1, 0);
}

static void leave_power(App *a) {
    show_list(a, &g_cfg, 0, g_cfg.entry_count);
}

static void power_action(App *a) {
    if (a->ui.selected == 2) {
        leave_power(a);
        return;
    }
    /* EfiResetCold = 0, EfiResetShutdown = 2 */
    if (a->fw.rt && a->fw.rt->ResetSystem)
        a->fw.rt->ResetSystem(a->ui.selected == 1 ? 2 : 0, EFI_SUCCESS, 0, NULL);
}

static void start_boot(App *a) {
    if (!a->config_ok || g_cfg.entry_count <= 0) return;
    cancel_timeout(a);
    if (a->ui.power_menu) {
        power_action(a);
        return;
    }
    if (a->ui.selected >= g_cfg.entry_count) {
        enter_power(a);
        return;
    }
    a->ui.pointer_visible = 0;
    set_screen(a, SCR_BOOT);
}

static void finish_boot(App *a) {
    int failed = fw_boot_entry(&a->fw, &g_cfg.entries[a->ui.selected], a->msg_err,
                               sizeof(a->msg_err), a->msg_detail, sizeof(a->msg_detail));
    /* We only get here if loading failed or the application returned. */
    if (a->fw.bs->SetWatchdogTimer) a->fw.bs->SetWatchdogTimer(0, 0, 0, NULL);
    fw_refresh_display(&a->fw);
    update_display_info(a);
    flush_input(a);
    if (failed) {
        show_message(a, "Boot failed", "The selected UEFI application could not be started.",
                     "ENTER / TAP  RETURN TO MENU");
    } else {
        a->ui.entrance = 0.0f;
        set_screen(a, SCR_MENU);
    }
}

/* ---- input ------------------------------------------------------------- */

static void enter_menu(App *a) {
    a->ui.entrance = 0.0f;
    set_screen(a, SCR_MENU);
}

static void open_info(App *a) {
    if (a->ui.selected >= a->ui.cfg->entry_count) a->ui.selected = 0;
    a->ui.info_scroll = 0.0f;
    set_screen(a, SCR_INFO);
}

/* Enter is held back for DOUBLE_US: a second press opens Information. */
static void menu_enter(App *a) {
    if (a->ui.power_menu) start_boot(a);
    else if (a->enter_at && fw_time_us() - a->enter_at < DOUBLE_US) open_info(a);
    else a->enter_at = fw_time_us();
}

static void on_key(App *a, uint16_t scan, uint16_t ch) {
    int enter = ch == '\r' || ch == '\n' || scan == SCAN_SUSPEND;
    a->dirty = 1;
    if (a->left) {
        cancel_timeout(a);
        wipe_end(a);
        return;
    }
    switch (a->screen) {
    case SCR_MENU:
        cancel_timeout(a);
        if (enter) {
            menu_enter(a);
            break;
        }
        a->enter_at = 0;
        if (scan == SCAN_UP) select_entry(a, a->ui.selected - 1);
        else if (scan == SCAN_DOWN) select_entry(a, a->ui.selected + 1);
        else if (scan == SCAN_HOME || scan == SCAN_PAGE_UP) select_entry(a, 0);
        else if (scan == SCAN_END || scan == SCAN_PAGE_DOWN) select_entry(a, a->ui.cfg->entry_count - (a->ui.power_menu ? 1 : 0));
        else if (scan == SCAN_ESC && a->ui.power_menu) leave_power(a);
        else if (scan == SCAN_F1 || ch == 'i' || ch == 'I') {
            open_info(a);
        }
        break;
    case SCR_INFO:
        if (scan == SCAN_UP) scroll_info(a, -120.0f * a->L.u);
        else if (scan == SCAN_DOWN) scroll_info(a, 120.0f * a->L.u);
        else if (scan == SCAN_PAGE_UP) scroll_info(a, -(float)a->L.info_sheet.h);
        else if (scan == SCAN_PAGE_DOWN) scroll_info(a, (float)a->L.info_sheet.h);
        /* Enter also closes: phones often have no Esc key. */
        else if (scan == SCAN_ESC || scan == SCAN_F1 || ch == 'i' || ch == 'I' || enter)
            set_screen(a, SCR_MENU);
        break;
    case SCR_MESSAGE:
        if (a->config_ok) {
            if (enter || scan == SCAN_ESC) enter_menu(a);
        } else if (ch == 'r' || ch == 'R' || enter) {
            load_config(a);
        } else if (scan == SCAN_ESC) {
            a->quit = 1;
        }
        break;
    default:
        break;
    }
}

static void on_pointer(App *a, const FwEvent *e) {
    a->ui.pointer_x = e->x;
    a->ui.pointer_y = e->y;
    a->ui.pointer_visible = a->fw.ptr_relative;
    if (a->ui.pointer_visible) a->dirty = 1;
    float threshold = 24.0f * a->L.u;
    if (a->left) {
        if (e->kind == FW_EV_DOWN) {
            cancel_timeout(a);
            wipe_end(a);
        }
        return;
    }

    if (e->kind == FW_EV_DOWN) {
        a->ui.pointer_down = 1;
        a->down_y = a->last_y = e->y;
        a->dragging = 0;
        a->down_hit = UI_HIT_NONE;
        cancel_timeout(a);
        if (a->screen == SCR_MENU) {
            a->down_hit = ui_menu_hit(&a->ui, e->x, e->y);
            if (a->down_hit == UI_HIT_INFO) a->ui.info_press = 1.0f;
            else if (a->down_hit != UI_HIT_NONE) {
                /* Focus follows the finger at once, even if released elsewhere. */
                a->enter_at = 0;
                select_entry(a, a->down_hit == UI_HIT_POWER ? a->ui.cfg->entry_count
                                                            : a->down_hit);
                a->ui.sel_motion = (float)a->ui.selected; /* no slide */
            }
        } else if (a->screen == SCR_INFO && ui_info_hit_back(&a->ui, e->x, e->y)) {
            a->down_hit = UI_HIT_INFO;
            a->ui.back_press = 1.0f;
        }
        a->dirty = 1;
    } else if (e->kind == FW_EV_MOVE && a->ui.pointer_down) {
        float moved = e->y - a->down_y;
        if (moved > threshold || moved < -threshold) a->dragging = 1;
        if (a->dragging) {
            float dy = e->y - a->last_y;
            if (a->screen == SCR_INFO) {
                scroll_info(a, -dy);
            } else if (a->screen == SCR_MENU && a->L.row_stride > 0.0f) {
                float v = a->scroll_target - dy / a->L.row_stride;
                float max = max_list_scroll(a);
                a->scroll_target = v < 0.0f ? 0.0f : (v > max ? max : v);
                a->ui.scroll = a->scroll_target;
                a->dirty = 1;
            }
        }
        a->last_y = e->y;
    } else if (e->kind == FW_EV_UP) {
        int hit = a->down_hit;
        a->ui.pointer_down = 0;
        a->ui.info_press = a->ui.back_press = 0.0f;
        a->down_hit = UI_HIT_NONE;
        a->dirty = 1;
        if (a->dragging) return;
        if (a->screen == SCR_MENU && hit != UI_HIT_NONE &&
                   ui_menu_hit(&a->ui, e->x, e->y) == hit) {
            if (hit == UI_HIT_INFO) {
                open_info(a);
            } else { /* tapping an entry boots it */
                select_entry(a, hit == UI_HIT_POWER ? a->ui.cfg->entry_count : hit);
                start_boot(a);
            }
        } else if (a->screen == SCR_INFO && hit == UI_HIT_INFO &&
                   ui_info_hit_back(&a->ui, e->x, e->y)) {
            set_screen(a, SCR_MENU);
        } else if (a->screen == SCR_MESSAGE) {
            if (a->config_ok) enter_menu(a);
            else load_config(a);
        }
    }
}

static void poll_input(App *a) {
    EFI_INPUT_KEY key;
    /* Bounded so a stuck key cannot starve rendering. */
    for (int i = 0; i < 8 && a->screen != SCR_BOOT && fw_read_key(&a->fw, &key); i++)
        on_key(a, key.ScanCode, key.UnicodeChar);

    float rel = 1.5f * a->L.u;
    if (a->fw.sptr && a->fw.sptr->Mode && a->fw.sptr->Mode->ResolutionX > 64)
        rel = 8.0f / (float)a->fw.sptr->Mode->ResolutionX;
    FwEvent ev[8];
    int n = fw_poll_pointer(&a->fw, ev, 8, rel);
    for (int i = 0; i < n && a->screen != SCR_BOOT; i++) on_pointer(a, &ev[i]);
}

/* ---- animation and drawing --------------------------------------------- */

/* Ease value towards target; returns 1 while it is still moving. */
static int approach(float *value, float target, float dt) {
    float d = target - *value;
    if (d < 0.002f && d > -0.002f) {
        int changed = *value != target;
        *value = target;
        return changed;
    }
    *value += d * ui_clamp01(dt * 16.0f);
    return 1;
}

static void update(App *a, float dt) {
    float t = seconds_since(a->screen_start);
    if (a->left) {
        a->dirty = 1;
        return;
    }
    switch (a->screen) {
    case SCR_MENU:
        if (a->ui.entrance < 1.0f) {
            a->ui.entrance = ui_clamp01(t / UI_ENTRANCE_DURATION);
            a->dirty = 1;
        }
        a->dirty |= approach(&a->ui.sel_motion, (float)a->ui.selected, dt);
        a->dirty |= approach(&a->ui.scroll, a->scroll_target, dt);
        if (a->enter_at && fw_time_us() - a->enter_at >= DOUBLE_US) {
            a->enter_at = 0;
            start_boot(a);
            break;
        }
        if (a->ui.timeout_running) {
            a->ui.timeout_remaining -= dt;
            a->dirty = 1;
            if (a->ui.timeout_remaining <= 0.0f) {
                a->ui.timeout_remaining = 0.0f;
                select_entry(a, g_cfg.default_index);
                start_boot(a);
            }
        }
        break;
    case SCR_BOOT:
        a->dirty = 1;
        break;
    case SCR_MESSAGE:
        if (t < 0.6f) a->dirty = 1;
        break;
    default:
        break;
    }
}

static void draw(App *a) {
    Gfx g;
    gfx_init(&g, a->fw.fb_w, a->fw.fb_h, a->fw.fb);
    float t = seconds_since(a->screen_start);
    if (a->left && a->wipe_start) {
        wipe_compose(a);
        fw_present(&a->fw, a->fw.fb, a->fw.fb_w, a->fw.fb_h);
        return;
    }
    if (a->left) a->ui.entrance = 1.0f;
    switch (a->screen) {
    case SCR_MENU:
        ui_render_menu(&g, &a->ui);
        break;
    case SCR_INFO:
        ui_render_info(&g, &a->ui);
        break;
    case SCR_BOOT:
        ui_render_booting(&g, &a->ui, &g_cfg.entries[a->ui.selected], t);
        break;
    case SCR_MESSAGE: {
        const char *lines[2] = {a->msg_err, a->msg_detail[0] ? a->msg_detail : NULL};
        ui_render_message(&g, &a->ui, a->msg_title, a->msg_subtitle, lines, 2, a->msg_hint, t);
        break;
    }
    }
    if (a->left) { /* first frame: keep the screen below, start the clock */
        xmemcpy(a->under, a->fw.fb, (size_t)a->fw.fb_w * (size_t)a->fw.fb_h * 4);
        wipe_compose(a);
        a->wipe_start = fw_time_us();
    }
    fw_present(&a->fw, a->fw.fb, a->fw.fb_w, a->fw.fb_h);
}

/* ---- entry ------------------------------------------------------------- */

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
    App *a = &g_app;
    char err[160];
    if (!fw_init(&a->fw, image, st, err, sizeof(err))) {
        fw_console_print("Ximi's Bootloader: ");
        fw_console_print(err);
        fw_console_print("\n");
        st->BootServices->Stall(5000000);
        return EFI_UNSUPPORTED;
    }
    a->ui.cfg = &g_cfg;
    xutf16_to_ascii(a->ui.fw_vendor, sizeof(a->ui.fw_vendor), st->FirmwareVendor);
    xsnprintf(a->ui.fw_revision, sizeof(a->ui.fw_revision), "0x%x", st->FirmwareRevision);
    update_display_info(a);
    flush_input(a);
    wipe_capture(a);
    load_config(a);
    if (a->config_ok) { /* drivers first, so touch works in the menu */
        fw_autoboot(&a->fw, &g_cfg);
        a->ui.warnings = g_cfg.issue_count;
        update_display_info(a);
        flush_input(a);
    }
    if (a->config_ok && g_cfg.theme == XBL_THEME_XIMI_CRASHDUMP) crash_intro(a);

    uint64_t last = fw_time_us(), last_clock = 0;
    while (!a->quit) {
        uint64_t now = fw_time_us();
        float dt = (float)(now - last) / 1000000.0f;
        last = now;
        if (now - last_clock >= 1000000ULL) {
            last_clock = now;
            update_clock(a);
        }
        poll_input(a);
        update(a, dt);
        if (a->dirty) {
            a->dirty = 0;
            draw(a);
        }
        if (a->screen == SCR_BOOT && seconds_since(a->screen_start) >= UI_BOOTING_DURATION) {
            draw(a); /* stays on screen while the image loads */
            finish_boot(a);
            last = fw_time_us();
        }
        a->fw.bs->Stall(4000);
    }
    return EFI_SUCCESS;
}
