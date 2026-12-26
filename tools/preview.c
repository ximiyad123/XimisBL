/* Host preview renderer for the Ximi's Bootloader UI.
 *
 * Compiles the platform-independent renderer with the system C compiler and
 * writes PPM screenshots without needing a full UEFI machine.  Usage:
 *
 *   preview <out-dir> [screen ...]
 *
 * Screens: menu, menu2, info, message, error, landscape,
 *          landinfo
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "gfx.h"
#include "ui.h"
#include "util.h"

static BootConfig g_cfg;

static void load_demo_config(void) {
    config_init(&g_cfg);
    const char *main_ini =
        "[ximisbl]\n"
        "timeout = 10\n"
        "default = Linux\n";
    config_parse_main(&g_cfg, main_ini);
    const char *entries =
        "[entry]\n"
        "name = Android\n"
        "icon = android\n"
        "path = \\EFI\\android\\bootaa64.efi\n"
        "cmdline = androidboot.slot_suffix=_a\n"
        "\n"
        "[entry]\n"
        "name = Windows\n"
        "icon = windows\n"
        "path = \\EFI\\Microsoft\\Boot\\bootmgfw.efi\n"
        "\n"
        "[entry]\n"
        "name = Linux\n"
        "icon = linux\n"
        "path = \\EFI\\linux\\vmlinuz.efi\n"
        "cmdline = root=/dev/nvme0n1p3 rw quiet splash\n"
        "\n"
        "[entry]\n"
        "name = Recovery\n"
        "icon = linux\n"
        "path = \\EFI\\linux\\recovery.efi\n"
        "cmdline = boot=recovery\n"
        "\n"
        "[entry]\n"
        "name = UEFI Shell\n"
        "icon = question\n"
        "path = \\EFI\\shell\\shellaa64.efi\n"
        "\n"
        "[entry]\n"
        "name = Shutdown\n"
        "icon = exit\n"
        "path = \\EFI\\tools\\shutdown.efi\n"
        "\n"
        "[entry]\n"
        "name = More Options\n"
        "icon = more\n"
        "path = \\EFI\\tools\\more.efi\n";
    config_parse_entries(&g_cfg, entries);
    config_resolve_default(&g_cfg);
}

static void base_state(UiState *s, int W, int H) {
    memset(s, 0, sizeof(*s));
    s->W = W;
    s->H = H;
    s->cfg = &g_cfg;
    s->selected = g_cfg.default_index;
    s->sel_motion = (float)s->selected;
    s->entrance = 1.0f;
    strcpy(s->clock, "12:48");
    strcpy(s->date, "SAT 26 DEC");
    strcpy(s->fw_vendor, "EDK II");
    strcpy(s->fw_revision, "AAVMF 20240800");
    strcpy(s->display, "1080 x 2400  GOP framebuffer");
    s->timeout_total = 10;
    s->timeout_remaining = 6.4f;
    s->timeout_running = 1;
    s->warnings = g_cfg.issue_count;
}

static void write_ppm(const char *path, Gfx *g) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", g->width, g->height);
    unsigned char *row = malloc((size_t)g->width * 3);
    for (int y = 0; y < g->height; y++) {
        for (int x = 0; x < g->width; x++) {
            uint32_t p = g->px[y * g->width + x];
            row[x * 3 + 0] = (unsigned char)((p >> 16) & 255);
            row[x * 3 + 1] = (unsigned char)((p >> 8) & 255);
            row[x * 3 + 2] = (unsigned char)(p & 255);
        }
        fwrite(row, 1, (size_t)g->width * 3, f);
    }
    free(row);
    fclose(f);
}

static Gfx g_gfx;

static int want(int argc, char **argv, const char *name) {
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], name)) return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *outdir = argc > 1 ? argv[1] : "build/preview";
    load_demo_config();

    int W = 1080, H = 2400;
    uint32_t *fb = malloc((size_t)W * H * 4);
    gfx_init(&g_gfx, W, H, fb);

    int only_landscape = 0;
    if (argc > 2) {
        for (int i = 2; i < argc; i++) {
            if (strncmp(argv[i], "land", 4) == 0) only_landscape = 1;
        }
    }

    UiState s;
    char path[512];
#define WANT(name) (argc <= 2 || want(argc, argv, name))

    if (WANT("menu")) {
        base_state(&s, W, H);
        ui_render_menu(&g_gfx, &s);
        snprintf(path, sizeof(path), "%s/menu.ppm", outdir);
        write_ppm(path, &g_gfx);
    }
    if (WANT("menu2")) {
        base_state(&s, W, H);
        s.selected = 4;
        s.sel_motion = 4.0f;
        s.scroll = 2.0f;
        ui_render_menu(&g_gfx, &s);
        snprintf(path, sizeof(path), "%s/menu2.ppm", outdir);
        write_ppm(path, &g_gfx);
    }
    if (WANT("info")) {
        base_state(&s, W, H);
        ui_render_info(&g_gfx, &s);
        snprintf(path, sizeof(path), "%s/info.ppm", outdir);
        write_ppm(path, &g_gfx);
        s.info_scroll = ui_info_max_scroll(&s);
        ui_render_info(&g_gfx, &s);
        snprintf(path, sizeof(path), "%s/info_bottom.ppm", outdir);
        write_ppm(path, &g_gfx);
    }
    if (WANT("message")) {
        base_state(&s, W, H);
        const char *lines[] = {"Failed to load \\EFI\\linux\\vmlinuz.efi", "Status: Not Found (0x800000000000000e)"};
        ui_render_message(&g_gfx, &s, "Boot failed", "The selected UEFI application could not be started.", lines, 2, "ENTER  RETURN TO MENU", 1.0f);
        snprintf(path, sizeof(path), "%s/message.ppm", outdir);
        write_ppm(path, &g_gfx);
    }
    if (WANT("error")) {
        base_state(&s, W, H);
        const char *lines[] = {"\\XimisBL\\config.ini could not be read from any file system.",
                               "Ensure the EFI system partition contains \\XimisBL with config.ini and entries.ini."};
        ui_render_message(&g_gfx, &s, "Configuration missing", "Ximi's Bootloader needs its configuration files before it can show the boot menu.", lines, 2, "R  RETRY    ESC  EXIT", 1.0f);
        snprintf(path, sizeof(path), "%s/error.ppm", outdir);
        write_ppm(path, &g_gfx);
    }

    if (!only_landscape || argc > 2) {
        int LW = 2400, LH = 1080;
        gfx_init(&g_gfx, LW, LH, fb);
        if (WANT("landscape")) {
            base_state(&s, LW, LH);
            strcpy(s.clock, "12:48");
            ui_render_menu(&g_gfx, &s);
            snprintf(path, sizeof(path), "%s/landscape.ppm", outdir);
            write_ppm(path, &g_gfx);
        }
        if (WANT("landinfo")) {
            base_state(&s, LW, LH);
            ui_render_info(&g_gfx, &s);
            snprintf(path, sizeof(path), "%s/landinfo.ppm", outdir);
            write_ppm(path, &g_gfx);
        }
    }
    free(fb);
    return 0;
}
