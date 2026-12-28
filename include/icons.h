/* Ximi's Bootloader - boot entry icons */
#ifndef XIMI_ICONS_H
#define XIMI_ICONS_H

#include <stdint.h>

typedef enum {
    ICON_ANDROID = 0,
    ICON_WINDOWS,
    ICON_LINUX,
    ICON_QUESTION,
    ICON_INFO,
    ICON_EXIT,
    ICON_MORE,
    ICON_TWRP,
    ICON_POWER,
    ICON_REBOOT,
    ICON_SETTINGS,
    ICON_SAVE,
    ICON_COUNT
} IconId;

#define ICON_MASK_SIZE 96

/* 8-bit coverage masks for the three operating-system icons.
 * Android, Windows and Linux artwork is derived from Papirus icon theme
 * (GPL-3.0-or-later) and converted to monochrome coverage masks. */
extern const uint8_t icon_mask_android[ICON_MASK_SIZE * ICON_MASK_SIZE];
extern const uint8_t icon_mask_windows[ICON_MASK_SIZE * ICON_MASK_SIZE];
extern const uint8_t icon_mask_linux[ICON_MASK_SIZE * ICON_MASK_SIZE];

/* TWRP logo, TeamWin artwork (src/icon_twrp.c). */
extern const uint8_t icon_mask_twrp[ICON_MASK_SIZE * ICON_MASK_SIZE];

extern const uint8_t icon_mask_power[ICON_MASK_SIZE * ICON_MASK_SIZE];
extern const uint8_t icon_mask_reboot[ICON_MASK_SIZE * ICON_MASK_SIZE];

/* Parse an icon name from entries.ini.  Returns 1 on success. */
int icon_from_name(const char *name, IconId *out);
const char *icon_name(IconId id);
const uint8_t *icon_mask(IconId id);

#endif /* XIMI_ICONS_H */
