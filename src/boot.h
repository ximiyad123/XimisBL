/* Ximi's Bootloader - firmware services wrapper */
#ifndef XIMI_BOOT_H
#define XIMI_BOOT_H

#include "efi.h"
#include "config.h"
#include <stddef.h>

typedef struct {
    EFI_HANDLE image;
    EFI_SYSTEM_TABLE *st;
    EFI_BOOT_SERVICES *bs;
    EFI_RUNTIME_SERVICES *rt;

    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    uint32_t *fb;               /* canonical 0x00RRGGBB back buffer */
    int fb_w, fb_h;

    EFI_SIMPLE_TEXT_INPUT_PROTOCOL *conin;
    EFI_SIMPLE_POINTER_PROTOCOL *sptr;
    EFI_ABSOLUTE_POINTER_PROTOCOL *aptr;

    /* Display presentation details (cached from GOP mode). */
    EFI_GRAPHICS_PIXEL_FORMAT pixfmt;
    EFI_PIXEL_BITMASK pixmask;
    uint32_t pix_stride;
    uint8_t *gop_base;
    uint32_t *blt_buf;
    uint32_t *shadow;           /* last presented frame, to send changed rows only */
    int shadow_valid;

    /* Configuration volume */
    EFI_HANDLE cfg_fs_handle;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *cfg_fs;

    /* Pointer state (logical screen coordinates) */
    float ptr_x, ptr_y;
    int ptr_down;
    int ptr_have;
    float ptr_last_x, ptr_last_y;
    int ptr_last_down;
    int ptr_relative;           /* a mouse has moved: draw the cursor */
} Fw;

enum {
    FW_EV_MOVE = 1,
    FW_EV_DOWN = 2,
    FW_EV_UP = 3,
    FW_EV_KEY = 4,
};

typedef struct {
    int kind;
    float x, y;
    uint16_t scan;
    uint16_t ch;
} FwEvent;

int fw_init(Fw *fw, EFI_HANDLE image, EFI_SYSTEM_TABLE *st, char *err, size_t errcap);
void fw_console_print(const char *text);
void fw_present(Fw *fw, const uint32_t *pixels, int w, int h);
void fw_refresh_display(Fw *fw);
int fw_load_config(Fw *fw, BootConfig *cfg, char *err, size_t errcap);
/* Write config.ini and entries.ini back to the configuration volume. */
int fw_save_config(Fw *fw, const BootConfig *cfg, char *err, size_t errcap);
/* Enumerate .efi files on the configuration volume. Returns the count. */
int fw_list_efi(Fw *fw, char paths[][XBL_PATH_CAP], int max_paths);
int fw_read_key(Fw *fw, EFI_INPUT_KEY *key);
void fw_get_time(Fw *fw, EFI_TIME *t);
int fw_poll_pointer(Fw *fw, FwEvent *events, int max_events, float rel_scale);
int fw_boot_entry(Fw *fw, const BootEntry *e, char *err, size_t errcap, char *detail,
                  size_t detailcap);
void fw_reset_pointer(Fw *fw);
/* Run every .efi in \XimisBL\autoboot in name order, then bind drivers. */
void fw_autoboot(Fw *fw, BootConfig *cfg);

uint64_t fw_time_us(void);

#endif /* XIMI_BOOT_H */
