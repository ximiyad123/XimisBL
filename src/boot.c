/* Ximi's Bootloader - firmware services wrapper */
#include "boot.h"
#include "util.h"
#include <stdbool.h>

static EFI_SYSTEM_TABLE *g_st;

/* ---- small helpers ----------------------------------------------------- */

static void *pool_alloc(Fw *fw, size_t size) {
    VOID *p = NULL;
    if (size == 0) size = 1;
    if (EFI_ERROR(fw->bs->AllocatePool(EfiLoaderData, size, &p))) return NULL;
    return p;
}

static void pool_free(Fw *fw, void *p) {
    if (p) fw->bs->FreePool(p);
}

static UINTN utf16_len(const CHAR16 *s) {
    UINTN n = 0;
    while (s[n]) n++;
    return n;
}

static void ascii_to_utf16(CHAR16 *dst, size_t cap, const char *src) {
    size_t i = 0;
    if (!cap) return;
    if (src) {
        for (; src[i] && i + 1 < cap; i++) dst[i] = (CHAR16)(unsigned char)src[i];
    }
    dst[i] = 0;
}

static void fmt_u64_hex(char *buf, size_t cap, const char *prefix, uint64_t v) {
    xsnprintf(buf, cap, "%s0x%llx", prefix, (unsigned long long)v);
}

uint64_t fw_time_us(void) {
    uint64_t cnt = 0, frq = 0;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(cnt));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
    if (frq == 0) return 0;
    return (cnt / frq) * 1000000ULL + ((cnt % frq) * 1000000ULL) / frq;
}

/* ---- console fallback -------------------------------------------------- */

void fw_console_print(const char *text) {
    if (!g_st || !g_st->ConOut || !text) return;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out = g_st->ConOut;
    CHAR16 buf[129];
    int n = 0;
    for (const char *p = text; ; p++) {
        char c = *p;
        if (c == '\n') { buf[n++] = '\r'; }
        if (c == '\0' || n >= 126) {
            buf[n++] = 0;
            out->OutputString(out, buf);
            n = 0;
            if (!c) break;
        }
        if (c != '\0') {
            if (c == '\r') continue;
            buf[n++] = (CHAR16)(unsigned char)c;
        }
    }
}

/* ---- graphics ---------------------------------------------------------- */

static void free_display_buffers(Fw *fw) {
    if (fw->shadow) pool_free(fw, fw->shadow);
    fw->shadow = NULL;
    if (fw->fb) { pool_free(fw, fw->fb); fw->fb = NULL; }
    if (fw->blt_buf) { pool_free(fw, fw->blt_buf); fw->blt_buf = NULL; }
    fw->fb_w = 0;
    fw->fb_h = 0;
}

static int setup_display(Fw *fw, char *err, size_t errcap) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = fw->gop;
    if (!gop || !gop->Mode || !gop->Mode->Info) {
        xstrlcpy(err, "No Graphics Output Protocol (GOP) is available.", errcap);
        return 0;
    }
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = gop->Mode->Info;
    uint32_t w = info->HorizontalResolution, h = info->VerticalResolution;
    if (w < 640 || h < 480) {
        /* Current mode is too small: look for the largest supported mode. */
        uint32_t best = gop->Mode->Mode;
        uint64_t best_area = (uint64_t)w * h;
        for (UINT32 m = 0; m < gop->Mode->MaxMode; m++) {
            UINTN sz = 0;
            EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mi = NULL;
            if (EFI_ERROR(gop->QueryMode(gop, m, &sz, &mi)) || !mi) continue;
            uint32_t mw = mi->HorizontalResolution, mh = mi->VerticalResolution;
            if (mw >= 640 && mh >= 480 && mw <= 8192 && mh <= 8192 &&
                mi->PixelFormat != PixelBltOnly) {
                uint64_t area = (uint64_t)mw * mh;
                if (area > best_area) { best_area = area; best = m; }
            }
            pool_free(fw, mi);
        }
        if (best != gop->Mode->Mode) {
            if (EFI_ERROR(gop->SetMode(gop, best))) {
                xstrlcpy(err, "The display mode is too small and could not be changed.", errcap);
                return 0;
            }
            info = gop->Mode->Info;
            w = info->HorizontalResolution;
            h = info->VerticalResolution;
        }
    }
    if (w < 320 || h < 240 || w > 8192 || h > 8192) {
        xsnprintf(err, errcap, "Unsupported display resolution: %ux%u.", w, h);
        return 0;
    }
    free_display_buffers(fw);
    fw->fb_w = (int)w;
    fw->fb_h = (int)h;
    fw->pixfmt = info->PixelFormat;
    fw->pixmask = info->PixelInformation;
    fw->pix_stride = info->PixelsPerScanLine;
    fw->gop_base = (uint8_t *)(uintptr_t)gop->Mode->FrameBufferBase;
    if (fw->pixfmt == PixelBltOnly || !fw->gop_base) {
        fw->blt_buf = pool_alloc(fw, (size_t)w * h * 4);
        if (!fw->blt_buf) {
            xstrlcpy(err, "Out of memory allocating the display buffer.", errcap);
            free_display_buffers(fw);
            return 0;
        }
    }
    fw->fb = pool_alloc(fw, (size_t)w * h * 4);
    if (!fw->fb) {
        xstrlcpy(err, "Out of memory allocating the frame buffer.", errcap);
        free_display_buffers(fw);
        return 0;
    }
    xmemset(fw->fb, 0, (size_t)w * h * 4);
    fw->shadow = pool_alloc(fw, (size_t)w * h * 4); /* optional */
    fw->shadow_valid = 0;
    return 1;
}

void fw_refresh_display(Fw *fw) {
    /* Re-read the current mode after an external application has run. */
    fw->shadow_valid = 0;
    if (!fw->gop || !fw->gop->Mode || !fw->gop->Mode->Info) return;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = fw->gop->Mode->Info;
    if ((int)info->HorizontalResolution == fw->fb_w && (int)info->VerticalResolution == fw->fb_h &&
        fw->fb && info->PixelFormat == fw->pixfmt &&
        info->PixelsPerScanLine == fw->pix_stride) {
        fw->gop_base = (uint8_t *)(uintptr_t)fw->gop->Mode->FrameBufferBase;
        return;
    }
    char err[128];
    if (!setup_display(fw, err, sizeof(err))) {
        /* Keep whatever buffer exists; the menu will be redrawn if possible. */
        fw_console_print("Ximi's Bootloader: could not restore the display: ");
        fw_console_print(err);
        fw_console_print("\r\n");
    }
}

static int row_differs(const uint32_t *a, const uint32_t *b, int w) {
    for (int x = 0; x < w; x++)
        if (a[x] != b[x]) return 1;
    return 0;
}

void fw_present(Fw *fw, const uint32_t *pixels, int w, int h) {
    if (!fw->gop || !pixels || w != fw->fb_w || h != fw->fb_h) return;
    /* Always go through Blt so the firmware tracks video damage and flushes it;
     * direct framebuffer writes leave stale artifacts on screen. Canonical
     * 0x00RRGGBB matches the byte order of EFI_GRAPHICS_OUTPUT_BLT_PIXEL. */
    /* Full-screen Blts are slow on phones: send only the band of rows that changed. */
    int y0 = 0, y1 = h;
    size_t row = (size_t)w * 4;
    if (fw->shadow) {
        if (fw->shadow_valid) {
            while (y0 < h && !row_differs(pixels + (size_t)y0 * w, fw->shadow + (size_t)y0 * w, w))
                y0++;
            while (y1 > y0 &&
                   !row_differs(pixels + (size_t)(y1 - 1) * w, fw->shadow + (size_t)(y1 - 1) * w, w))
                y1--;
        }
        if (y0 >= y1) return;
        xmemcpy(fw->shadow + (size_t)y0 * w, pixels + (size_t)y0 * w, (size_t)(y1 - y0) * row);
        fw->shadow_valid = 1;
    }
    fw->gop->Blt(fw->gop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)(uintptr_t)pixels,
                 EfiBltBufferToVideo, 0, (UINTN)y0, 0, (UINTN)y0, (UINTN)w, (UINTN)(y1 - y0), row);
}

/* ---- init -------------------------------------------------------------- */

static void find_pointers(Fw *fw) {
    EFI_SIMPLE_POINTER_PROTOCOL *sp = NULL;
    if (!EFI_ERROR(fw->bs->LocateProtocol((EFI_GUID *)&gEfiSimplePointerProtocolGuid, NULL,
                                          (VOID **)&sp))) {
        fw->sptr = sp;
    }
    EFI_ABSOLUTE_POINTER_PROTOCOL *ap = NULL;
    if (!EFI_ERROR(fw->bs->LocateProtocol((EFI_GUID *)&gEfiAbsolutePointerProtocolGuid, NULL,
                                          (VOID **)&ap))) {
        fw->aptr = ap;
    }
}

int fw_init(Fw *fw, EFI_HANDLE image, EFI_SYSTEM_TABLE *st, char *err, size_t errcap) {
    xmemset(fw, 0, sizeof(*fw));
    fw->image = image;
    fw->st = st;
    fw->bs = st->BootServices;
    fw->rt = st->RuntimeServices;
    fw->conin = st->ConIn;
    g_st = st;
    if (err && errcap) err[0] = '\0';

    /* Make sure the firmware watchdog does not reset the machine mid-menu. */
    if (fw->bs->SetWatchdogTimer) fw->bs->SetWatchdogTimer(0, 0, 0, NULL);

    EFI_STATUS s = fw->bs->LocateProtocol((EFI_GUID *)&gEfiGraphicsOutputProtocolGuid, NULL,
                                          (VOID **)&fw->gop);
    if (EFI_ERROR(s) || !fw->gop) {
        xstrlcpy(err, "No Graphics Output Protocol (GOP) is available.", errcap);
        return 0;
    }
    if (!setup_display(fw, err, errcap)) return 0;

    find_pointers(fw);
    return 1;
}

void fw_reset_pointer(Fw *fw) {
    fw->ptr_have = 0;
    fw->ptr_down = 0;
    fw->ptr_last_down = 0;
}

/* ---- files ------------------------------------------------------------- */

static EFI_STATUS file_read_handle(Fw *fw, EFI_FILE_PROTOCOL *file, char **out, size_t *out_size) {
    size_t cap = 4096, len = 0;
    char *buf = pool_alloc(fw, cap + 1);
    if (!buf) return EFI_OUT_OF_RESOURCES;
    EFI_STATUS s = EFI_SUCCESS;
    for (;;) {
        if (len + 1 >= cap) {
            size_t ncap = cap * 2;
            if (ncap > 512 * 1024) { s = EFI_BUFFER_TOO_SMALL; break; }
            char *nb = pool_alloc(fw, ncap + 1);
            if (!nb) { s = EFI_OUT_OF_RESOURCES; break; }
            xmemcpy(nb, buf, len);
            pool_free(fw, buf);
            buf = nb;
            cap = ncap;
        }
        UINTN chunk = (UINTN)(cap - len);
        if (chunk > 16384) chunk = 16384;
        UINTN got = chunk;
        EFI_STATUS rs = file->Read(file, &got, buf + len);
        if (EFI_ERROR(rs)) {
            if (rs == EFI_END_OF_FILE) { s = EFI_SUCCESS; break; }
            s = rs;
            break;
        }
        len += (size_t)got;
        if (got == 0) break;
    }
    if (EFI_ERROR(s)) {
        pool_free(fw, buf);
        *out = NULL;
        if (out_size) *out_size = 0;
        return s;
    }
    buf[len] = '\0';
    *out = buf;
    if (out_size) *out_size = len;
    return EFI_SUCCESS;
}

static EFI_STATUS read_file_from(Fw *fw, EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs, const char *ascii_path,
                                 bool *exists, char **out, size_t *out_size) {
    *out = NULL;
    if (out_size) *out_size = 0;
    if (exists) *exists = false;
    EFI_FILE_PROTOCOL *root = NULL;
    EFI_STATUS s = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(s) || !root) return s;
    CHAR16 pathw[XBL_PATH_CAP];
    ascii_to_utf16(pathw, sizeof(pathw) / sizeof(pathw[0]), ascii_path);
    EFI_FILE_PROTOCOL *file = NULL;
    s = root->Open(root, &file, pathw, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(s) || !file) {
        root->Close(root);
        return s;
    }
    if (exists) *exists = true;
    if (!out) {
        file->Close(file);
        root->Close(root);
        return EFI_SUCCESS;
    }
    s = file_read_handle(fw, file, out, out_size);
    file->Close(file);
    root->Close(root);
    return s;
}

static int file_exists_on_cfg(Fw *fw, const CHAR16 *pathw) {
    if (!fw->cfg_fs) return 0;
    EFI_FILE_PROTOCOL *root = NULL, *file = NULL;
    if (EFI_ERROR(fw->cfg_fs->OpenVolume(fw->cfg_fs, &root)) || !root) return 0;
    EFI_STATUS s = root->Open(root, &file, (CHAR16 *)pathw, EFI_FILE_MODE_READ, 0);
    if (!EFI_ERROR(s) && file) file->Close(file);
    root->Close(root);
    return !EFI_ERROR(s) && file != NULL;
}

/* ---- configuration loading -------------------------------------------- */

int fw_load_config(Fw *fw, BootConfig *cfg, char *err, size_t errcap) {
    config_init(cfg);
    fw->cfg_fs = NULL;
    fw->cfg_fs_handle = NULL;

    EFI_HANDLE *handles = NULL;
    UINTN handle_count = 0;
    fw->bs->LocateHandleBuffer(ByProtocol, (EFI_GUID *)&gEfiSimpleFileSystemProtocolGuid, NULL,
                               &handle_count, &handles);
    EFI_HANDLE preferred = NULL;
    EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
    if (!EFI_ERROR(fw->bs->HandleProtocol(fw->image, (EFI_GUID *)&gEfiLoadedImageProtocolGuid,
                                          (VOID **)&li)) && li) {
        preferred = li->DeviceHandle;
    }

    int saw_config = 0;
    int missing_entries = 0;
    char *main_text = NULL, *entries_text = NULL;
    size_t main_size = 0, entries_size = 0;
    EFI_HANDLE chosen_handle = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *chosen_fs = NULL;

    for (UINTN pass = 0; pass < handle_count + 1 && !chosen_fs; pass++) {
        EFI_HANDLE h = pass == 0 ? preferred : handles[pass - 1];
        if (!h) continue;
        if (pass > 0 && h == preferred) continue;
        EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
        if (EFI_ERROR(fw->bs->HandleProtocol(h, (EFI_GUID *)&gEfiSimpleFileSystemProtocolGuid,
                                             (VOID **)&fs)) || !fs) continue;
        bool exists = false;
        char *mt = NULL;
        size_t ms = 0;
        EFI_STATUS s = read_file_from(fw, fs, "\\XimisBL\\config.ini", &exists, &mt, &ms);
        if (EFI_ERROR(s) || !exists || !mt) { if (mt) pool_free(fw, mt); continue; }
        saw_config = 1;
        char *et = NULL;
        size_t es = 0;
        bool eexists = false;
        EFI_STATUS es2 = read_file_from(fw, fs, "\\XimisBL\\entries.ini", &eexists, &et, &es);
        if (EFI_ERROR(es2) || !eexists || !et) {
            missing_entries = 1;
            if (et) pool_free(fw, et);
            pool_free(fw, mt);
            continue;
        }
        chosen_handle = h;
        chosen_fs = fs;
        main_text = mt;
        main_size = ms;
        entries_text = et;
        entries_size = es;
        break;
    }
    if (handles) pool_free(fw, handles);

    if (!chosen_fs) {
        if (saw_config || missing_entries) {
            xstrlcpy(err, "\\XimisBL\\entries.ini is missing on the configuration volume.", errcap);
        } else {
            xstrlcpy(err, "\\XimisBL\\config.ini was not found on any file system.", errcap);
        }
        return 1;
    }
    fw->cfg_fs_handle = chosen_handle;
    fw->cfg_fs = chosen_fs;

    config_parse_main(cfg, main_text);
    config_parse_entries(cfg, entries_text);
    pool_free(fw, main_text);
    pool_free(fw, entries_text);
    (void)main_size;
    (void)entries_size;

    if (cfg->entry_count <= 0) {
        xstrlcpy(err, "No valid boot entries were found in \\XimisBL\\entries.ini.", errcap);
        return 2;
    }
    config_resolve_default(cfg);
    return 0;
}

/* ---- configuration saving --------------------------------------------- */

static void append_text(char *out, size_t cap, size_t *len, const char *text) {
    size_t n = xstrlen(text);
    if (*len + 1 < cap) {
        size_t room = cap - 1 - *len;
        if (n > room) n = room;
        xmemcpy(out + *len, text, n);
        *len += n;
        out[*len] = '\0';
    }
}

static void append_fmt(char *out, size_t cap, size_t *len, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    xvsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    append_text(out, cap, len, tmp);
}

static EFI_STATUS write_file_on(Fw *fw, const char *ascii_path, const char *data, size_t len) {
    if (!fw->cfg_fs) return EFI_NOT_READY;
    EFI_FILE_PROTOCOL *root = NULL;
    EFI_STATUS s = fw->cfg_fs->OpenVolume(fw->cfg_fs, &root);
    if (EFI_ERROR(s) || !root) return s;
    CHAR16 pathw[XBL_PATH_CAP];
    ascii_to_utf16(pathw, sizeof(pathw) / sizeof(pathw[0]), ascii_path);
    EFI_FILE_PROTOCOL *file = NULL;
    s = root->Open(root, &file, pathw, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (EFI_ERROR(s) || !file) {
        root->Close(root);
        return s;
    }
    /* Delete and recreate so an older, longer file cannot leave trailing bytes. */
    s = file->Delete(file);
    if (EFI_ERROR(s)) {
        file->Close(file);
        root->Close(root);
        return s;
    }
    file = NULL;
    s = root->Open(root, &file, pathw, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (EFI_ERROR(s) || !file) {
        root->Close(root);
        return s;
    }
    const char *p = data;
    UINTN remaining = (UINTN)len;
    while (remaining > 0) {
        UINTN chunk = remaining;
        s = file->Write(file, &chunk, (VOID *)p);
        if (EFI_ERROR(s) || chunk == 0) break;
        p += chunk;
        remaining -= chunk;
    }
    if (!EFI_ERROR(s)) {
        s = file->Flush(file);
    }
    file->Close(file);
    root->Close(root);
    return s;
}

int fw_save_config(Fw *fw, const BootConfig *cfg, char *err, size_t errcap) {
    static char text[65536];
    size_t len = 0;
    text[0] = '\0';
    const char *def = cfg->default_name[0] ? cfg->default_name : "";
    if (!def[0] && cfg->entry_count > 0 && cfg->default_index >= 0 &&
        cfg->default_index < cfg->entry_count) {
        def = cfg->entries[cfg->default_index].name;
    }
    append_fmt(text, sizeof(text), &len,
               "[ximisbl]\n"
               "# Seconds before the default entry boots. 0 disables auto-boot.\n"
               "timeout = %d\n"
               "# Theme preset: monochrome (default) or ximi-crashdump\n"
               "theme = %s\n"
               "# Must match an entry's name.\n"
               "default = %s\n",
               cfg->timeout_seconds,
               cfg->theme == XBL_THEME_XIMI_CRASHDUMP ? "ximi-crashdump" : "monochrome",
               def);
    EFI_STATUS s1 = write_file_on(fw, "\\XimisBL\\config.ini", text, len);
    if (EFI_ERROR(s1)) {
        xsnprintf(err, errcap, "Could not write config.ini (status 0x%llx).", (unsigned long long)s1);
        return 1;
    }

    len = 0;
    text[0] = '\0';
    append_text(text, sizeof(text), &len,
                "# Boot entries managed from the Settings page.\n");
    for (int i = 0; i < cfg->entry_count; i++) {
        const BootEntry *e = &cfg->entries[i];
        const char *ic = e->icon_name[0] ? e->icon_name : icon_name(e->icon);
        append_fmt(text, sizeof(text), &len, "\n[entry]\nname = %s\nicon = %s\npath = %s\ncmdline = %s\n",
                   e->name, ic, e->path, e->cmdline);
    }
    EFI_STATUS s2 = write_file_on(fw, "\\XimisBL\\entries.ini", text, len);
    if (EFI_ERROR(s2)) {
        xsnprintf(err, errcap, "Could not write entries.ini (status 0x%llx).", (unsigned long long)s2);
        return 1;
    }
    return 0;
}

static void scan_efi_dir(Fw *fw, EFI_FILE_PROTOCOL *dir, const char *prefix,
                         char paths[][XBL_PATH_CAP], int max_paths, int *count, int depth) {
    (void)fw;
    UINT64 info_buf[128];
    for (;;) {
        UINTN size = sizeof(info_buf);
        if (EFI_ERROR(dir->Read(dir, &size, info_buf)) || size == 0) break;
        EFI_FILE_INFO *fi = (EFI_FILE_INFO *)info_buf;
        char name[192];
        xutf16_to_ascii(name, sizeof(name), fi->FileName);
        if (!name[0] || xstrcmp(name, ".") == 0 || xstrcmp(name, "..") == 0) continue;
        char path[XBL_PATH_CAP];
        if (prefix[0]) xsnprintf(path, sizeof(path), "%s\\%s", prefix, name);
        else xsnprintf(path, sizeof(path), "\\%s", name);
        if (fi->Attribute & 0x10) {
            if (depth < 7) {
                EFI_FILE_PROTOCOL *sub = NULL;
                if (!EFI_ERROR(dir->Open(dir, &sub, fi->FileName, EFI_FILE_MODE_READ, 0)) && sub) {
                    scan_efi_dir(fw, sub, path, paths, max_paths, count, depth + 1);
                    sub->Close(sub);
                }
            }
        } else if (xendswith_ci(name, ".efi")) {
            if (*count < max_paths) {
                xstrlcpy(paths[*count], path, XBL_PATH_CAP);
                (*count)++;
            }
        }
    }
}

int fw_list_efi(Fw *fw, char paths[][XBL_PATH_CAP], int max_paths) {
    if (!fw->cfg_fs || !paths || max_paths <= 0) return 0;
    EFI_FILE_PROTOCOL *root = NULL;
    if (EFI_ERROR(fw->cfg_fs->OpenVolume(fw->cfg_fs, &root)) || !root) return 0;
    int count = 0;
    scan_efi_dir(fw, root, "", paths, max_paths, &count, 0);
    root->Close(root);
    for (int i = 1; i < count; i++) {
        char key[XBL_PATH_CAP];
        xstrlcpy(key, paths[i], sizeof(key));
        int j = i;
        while (j > 0 && xstrcasecmp(paths[j - 1], key) > 0) {
            xstrlcpy(paths[j], paths[j - 1], XBL_PATH_CAP);
            j--;
        }
        xstrlcpy(paths[j], key, XBL_PATH_CAP);
    }
    return count;
}

/* ---- input polling ----------------------------------------------------- */

int fw_read_key(Fw *fw, EFI_INPUT_KEY *key) {
    if (!fw->conin) return 0;
    return !EFI_ERROR(fw->conin->ReadKeyStroke(fw->conin, key));
}

void fw_get_time(Fw *fw, EFI_TIME *t) {
    xmemset(t, 0, sizeof(*t));
    if (!fw->rt) return;
    if (EFI_ERROR(fw->rt->GetTime(t, NULL))) xmemset(t, 0, sizeof(*t));
}

static float clampf_b(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

int fw_poll_pointer(Fw *fw, FwEvent *events, int max_events, float rel_scale) {
    int n = 0;
    if (!fw->fb_w || !fw->fb_h) return 0;
    if (!fw->ptr_have) {
        fw->ptr_have = 1;
        fw->ptr_x = (float)fw->fb_w * 0.5f;
        fw->ptr_y = (float)fw->fb_h * 0.5f;
        fw->ptr_down = 0;
    }
    if (fw->aptr && fw->aptr->Mode) {
        EFI_ABSOLUTE_POINTER_MODE *m = fw->aptr->Mode;
        EFI_ABSOLUTE_POINTER_STATE st;
        if (!EFI_ERROR(fw->aptr->GetState(fw->aptr, &st))) {
            float x = fw->ptr_x, y = fw->ptr_y;
            if (m->AbsoluteMaxX > m->AbsoluteMinX) {
                float ax = (float)(st.CurrentX > m->AbsoluteMinX ? st.CurrentX - m->AbsoluteMinX : 0);
                x = ax * (float)(fw->fb_w - 1) / (float)(m->AbsoluteMaxX - m->AbsoluteMinX);
            }
            if (m->AbsoluteMaxY > m->AbsoluteMinY) {
                float ay = (float)(st.CurrentY > m->AbsoluteMinY ? st.CurrentY - m->AbsoluteMinY : 0);
                y = ay * (float)(fw->fb_h - 1) / (float)(m->AbsoluteMaxY - m->AbsoluteMinY);
            }
            x = clampf_b(x, 0.0f, (float)(fw->fb_w - 1));
            y = clampf_b(y, 0.0f, (float)(fw->fb_h - 1));
            int down = (st.ActiveButtons & EFI_ABSP_TouchActive) ? 1 : 0;
            if (x != fw->ptr_x || y != fw->ptr_y) {
                fw->ptr_x = x;
                fw->ptr_y = y;
                if (n < max_events) {
                    events[n].kind = FW_EV_MOVE;
                    events[n].x = x;
                    events[n].y = y;
                    n++;
                }
            }
            if (down != fw->ptr_down) {
                fw->ptr_down = down;
                if (n < max_events) {
                    events[n].kind = down ? FW_EV_DOWN : FW_EV_UP;
                    events[n].x = fw->ptr_x;
                    events[n].y = fw->ptr_y;
                    n++;
                }
            }
        }
    }
    /* Not an else: firmware often exposes an idle virtual absolute pointer
     * (ConSplitter), which must not hide a real mouse. */
    if (fw->sptr) {
        EFI_SIMPLE_POINTER_STATE st;
        if (!EFI_ERROR(fw->sptr->GetState(fw->sptr, &st))) {
            if (st.RelativeMovementX || st.RelativeMovementY) {
                fw->ptr_relative = 1;
                fw->ptr_x = clampf_b(fw->ptr_x + (float)st.RelativeMovementX * rel_scale, 0.0f,
                                     (float)(fw->fb_w - 1));
                fw->ptr_y = clampf_b(fw->ptr_y + (float)st.RelativeMovementY * rel_scale, 0.0f,
                                     (float)(fw->fb_h - 1));
                if (n < max_events) {
                    events[n].kind = FW_EV_MOVE;
                    events[n].x = fw->ptr_x;
                    events[n].y = fw->ptr_y;
                    n++;
                }
            }
            int down = st.LeftButton ? 1 : 0;
            if (down != fw->ptr_down) {
                fw->ptr_down = down;
                if (n < max_events) {
                    events[n].kind = down ? FW_EV_DOWN : FW_EV_UP;
                    events[n].x = fw->ptr_x;
                    events[n].y = fw->ptr_y;
                    n++;
                }
            }
        }
    }
    return n;
}

/* ---- booting ----------------------------------------------------------- */

static EFI_DEVICE_PATH_PROTOCOL *build_file_device_path(Fw *fw, EFI_HANDLE fs_handle,
                                                        const CHAR16 *pathw) {
    EFI_DEVICE_PATH_PROTOCOL *base = NULL;
    if (EFI_ERROR(fw->bs->HandleProtocol(fs_handle, (EFI_GUID *)&gEfiDevicePathProtocolGuid,
                                         (VOID **)&base)) || !base) {
        return NULL;
    }
    UINT8 *p = (UINT8 *)base;
    UINTN base_len = 0;
    for (;;) {
        if (base_len > 8192) return NULL;
        EFI_DEVICE_PATH_PROTOCOL *node = (EFI_DEVICE_PATH_PROTOCOL *)(p + base_len);
        UINT16 nl = (UINT16)(node->Length[0] | ((UINT16)node->Length[1] << 8));
        if (nl < 4) return NULL;
        if (node->Type == DEVICE_PATH_END && node->SubType == DEVICE_PATH_END_SUBTYPE) break;
        base_len += nl;
    }
    UINTN plen = utf16_len(pathw);
    UINTN file_node_len = 4 + (plen + 1) * 2;
    UINTN total = base_len + file_node_len + 4;
    UINT8 *buf = pool_alloc(fw, total);
    if (!buf) return NULL;
    xmemcpy(buf, base, base_len);
    UINT8 *fn = buf + base_len;
    UINT16 fl = (UINT16)file_node_len;
    fn[0] = DEVICE_PATH_MEDIA;
    fn[1] = MEDIA_FILE_PATH;
    fn[2] = (UINT8)(fl & 0xFF);
    fn[3] = (UINT8)(fl >> 8);
    xmemcpy(fn + 4, pathw, (plen + 1) * 2);
    UINT8 *end = fn + file_node_len;
    end[0] = DEVICE_PATH_END;
    end[1] = DEVICE_PATH_END_SUBTYPE;
    end[2] = 4;
    end[3] = 0;
    return (EFI_DEVICE_PATH_PROTOCOL *)buf;
}

int fw_boot_entry(Fw *fw, const BootEntry *e, char *err, size_t errcap, char *detail,
                  size_t detailcap) {
    if (err && errcap) err[0] = '\0';
    if (detail && detailcap) detail[0] = '\0';
    if (!fw->cfg_fs) {
        xstrlcpy(err, "No configuration volume is available to load the application from.", errcap);
        return 1;
    }
    CHAR16 pathw[XBL_PATH_CAP];
    ascii_to_utf16(pathw, sizeof(pathw) / sizeof(pathw[0]), e->path);
    if (!file_exists_on_cfg(fw, pathw)) {
        xstrlcpy(err, "The selected UEFI application was not found on the configuration volume.",
                 errcap);
        xsnprintf(detail, detailcap, "%s  (EFI_NOT_FOUND)", e->path);
        return 1;
    }

    EFI_DEVICE_PATH_PROTOCOL *dp = build_file_device_path(fw, fw->cfg_fs_handle, pathw);
    EFI_HANDLE child = NULL;
    EFI_STATUS s = EFI_NOT_FOUND;
    if (dp) {
        s = fw->bs->LoadImage(0, fw->image, dp, NULL, 0, &child);
        pool_free(fw, dp);
    }
    if (dp == NULL || EFI_ERROR(s) || !child) {
        /* Fallback: read the file into memory and load it from a source buffer. */
        char *buf = NULL;
        size_t size = 0;
        bool exists = false;
        EFI_STATUS rs = read_file_from(fw, fw->cfg_fs, e->path, &exists, &buf, &size);
        if (!EFI_ERROR(rs) && buf && size > 0) {
            EFI_HANDLE child2 = NULL;
            EFI_STATUS s2 = fw->bs->LoadImage(0, fw->image, NULL, buf, (UINTN)size, &child2);
            pool_free(fw, buf);
            if (!EFI_ERROR(s2) && child2) {
                child = child2;
                s = EFI_SUCCESS;
            } else {
                s = s2;
            }
        } else {
            if (buf) pool_free(fw, buf);
            if (!EFI_ERROR(s)) s = rs;
        }
    }
    if (EFI_ERROR(s) || !child) {
        xsnprintf(err, errcap, "Firmware LoadImage failed for the selected application.");
        xsnprintf(detail, detailcap, "%s  (status 0x%llx)", e->path, (unsigned long long)s);
        return 1;
    }

    EFI_LOADED_IMAGE_PROTOCOL *child_li = NULL;
    void *opts = NULL;
    if (!EFI_ERROR(fw->bs->HandleProtocol(child, (EFI_GUID *)&gEfiLoadedImageProtocolGuid,
                                          (VOID **)&child_li)) && child_li) {
        if (e->cmdline[0]) {
            size_t clen = xstrlen(e->cmdline);
            CHAR16 *w = pool_alloc(fw, (clen + 1) * 2);
            if (w) {
                for (size_t i = 0; i <= clen; i++) w[i] = (CHAR16)(unsigned char)e->cmdline[i];
                child_li->LoadOptions = w;
                child_li->LoadOptionsSize = (UINT32)((clen + 1) * 2);
                opts = w;
            }
        } else {
            child_li->LoadOptions = NULL;
            child_li->LoadOptionsSize = 0;
        }
    }

    UINTN exit_data_size = 0;
    CHAR16 *exit_data = NULL;
    EFI_STATUS start = fw->bs->StartImage(child, &exit_data_size, &exit_data);
    if (opts) pool_free(fw, opts);
    if (EFI_ERROR(start)) {
        xsnprintf(err, errcap, "The application was loaded but StartImage returned an error.");
        xsnprintf(detail, detailcap, "%s  (status 0x%llx)", e->path, (unsigned long long)start);
        fw->bs->UnloadImage(child);
        return 1;
    }
    return 0;
}

/* ---- autoboot ---------------------------------------------------------- */

#define AUTOBOOT_DIR "\\XimisBL\\autoboot"
#define AUTOBOOT_MAX 32
#define AUTOBOOT_NAME 96

typedef EFI_STATUS (EFIAPI *ConnectFn)(EFI_HANDLE, EFI_HANDLE *, void *, BOOLEAN);

void fw_autoboot(Fw *fw, BootConfig *cfg) {
    static char names[AUTOBOOT_MAX][AUTOBOOT_NAME];
    static UINT64 info_buf[128]; /* aligned room for one EFI_FILE_INFO */
    int count = 0;
    EFI_FILE_PROTOCOL *root = NULL, *dir = NULL;
    if (!fw->cfg_fs || EFI_ERROR(fw->cfg_fs->OpenVolume(fw->cfg_fs, &root)) || !root) return;
    CHAR16 dirw[XBL_PATH_CAP];
    ascii_to_utf16(dirw, XBL_PATH_CAP, AUTOBOOT_DIR);
    if (EFI_ERROR(root->Open(root, &dir, dirw, EFI_FILE_MODE_READ, 0)) || !dir) {
        root->Close(root);
        return; /* the folder is optional */
    }
    for (;;) {
        UINTN size = sizeof(info_buf);
        if (EFI_ERROR(dir->Read(dir, &size, info_buf)) || size == 0) break;
        EFI_FILE_INFO *fi = (EFI_FILE_INFO *)info_buf;
        if (fi->Attribute & 0x10) continue; /* directory */
        char name[AUTOBOOT_NAME];
        xutf16_to_ascii(name, sizeof(name), fi->FileName);
        if (name[0] == '.' || !xendswith_ci(name, ".efi")) continue;
        if (count >= AUTOBOOT_MAX) {
            config_add_issue(cfg, "autoboot: more than %d files, rest ignored", AUTOBOOT_MAX);
            break;
        }
        /* insertion sort, case-insensitive */
        int i = count++;
        for (; i > 0 && xstrcasecmp(name, names[i - 1]) < 0; i--)
            xmemcpy(names[i], names[i - 1], AUTOBOOT_NAME);
        xstrlcpy(names[i], name, AUTOBOOT_NAME);
    }
    dir->Close(dir);
    root->Close(root);
    if (!count) return;

    for (int i = 0; i < count; i++) {
        static BootEntry e;
        char err[192], detail[320];
        xmemset(&e, 0, sizeof(e));
        xsnprintf(e.path, sizeof(e.path), "%s\\%s", AUTOBOOT_DIR, names[i]);
        if (fw_boot_entry(fw, &e, err, sizeof(err), detail, sizeof(detail)))
            config_add_issue(cfg, "autoboot: '%s' failed: %s", names[i], detail);
    }

    /* Let the new drivers bind to their devices, then look for input again. */
    EFI_HANDLE *handles = NULL;
    UINTN n = 0;
    ConnectFn connect = (ConnectFn)fw->bs->ConnectController;
    if (connect && !EFI_ERROR(fw->bs->LocateHandleBuffer(AllHandles, NULL, NULL, &n, &handles))) {
        for (UINTN i = 0; i < n; i++) connect(handles[i], NULL, NULL, 1);
        pool_free(fw, handles);
    }
    if (fw->bs->SetWatchdogTimer) fw->bs->SetWatchdogTimer(0, 0, 0, NULL);
    find_pointers(fw);
    fw_reset_pointer(fw);
    fw_refresh_display(fw);
}
