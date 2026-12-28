/* Ximi's Bootloader - icon registry */
#include "icons.h"
#include "util.h"

int icon_from_name(const char *name, IconId *out) {
    if (!name || !*name) return 0;
    if (!xstrcasecmp(name, "android")) { *out = ICON_ANDROID; return 1; }
    if (!xstrcasecmp(name, "windows")) { *out = ICON_WINDOWS; return 1; }
    if (!xstrcasecmp(name, "linux")) { *out = ICON_LINUX; return 1; }
    if (!xstrcasecmp(name, "question") || !xstrcasecmp(name, "question-mark") ||
        !xstrcasecmp(name, "questionmark") ||
        !xstrcasecmp(name, "help") || !xstrcasecmp(name, "unknown")) {
        *out = ICON_QUESTION; return 1;
    }
    if (!xstrcasecmp(name, "info") || !xstrcasecmp(name, "information") ||
        !xstrcasecmp(name, "information-mark") ||
        !xstrcasecmp(name, "informationmark")) {
        *out = ICON_INFO; return 1;
    }
    if (!xstrcasecmp(name, "exit") || !xstrcasecmp(name, "quit") ||
        !xstrcasecmp(name, "logout")) {
        *out = ICON_EXIT; return 1;
    }
    if (!xstrcasecmp(name, "more") || !xstrcasecmp(name, "dots") ||
        !xstrcasecmp(name, "three-dots") || !xstrcasecmp(name, "three_dots") ||
        !xstrcasecmp(name, "ellipsis")) {
        *out = ICON_MORE; return 1;
    }
    if (!xstrcasecmp(name, "twrp") || !xstrcasecmp(name, "teamwin")) {
        *out = ICON_TWRP; return 1;
    }
    if (!xstrcasecmp(name, "power") || !xstrcasecmp(name, "shutdown")) {
        *out = ICON_POWER; return 1;
    }
    if (!xstrcasecmp(name, "reboot") || !xstrcasecmp(name, "restart")) {
        *out = ICON_REBOOT; return 1;
    }
    if (!xstrcasecmp(name, "settings") || !xstrcasecmp(name, "config")) {
        *out = ICON_SETTINGS; return 1;
    }
    return 0;
}

const char *icon_name(IconId id) {
    switch (id) {
    case ICON_ANDROID: return "android";
    case ICON_WINDOWS: return "windows";
    case ICON_LINUX: return "linux";
    case ICON_QUESTION: return "question";
    case ICON_INFO: return "info";
    case ICON_EXIT: return "exit";
    case ICON_MORE: return "more";
    case ICON_TWRP: return "twrp";
    case ICON_POWER: return "power";
    case ICON_REBOOT: return "reboot";
    case ICON_SETTINGS: return "settings";
    case ICON_SAVE: return "save";
    default: return "question";
    }
}

const uint8_t *icon_mask(IconId id) {
    switch (id) {
    case ICON_ANDROID: return icon_mask_android;
    case ICON_WINDOWS: return icon_mask_windows;
    case ICON_LINUX: return icon_mask_linux;
    case ICON_TWRP: return icon_mask_twrp;
    case ICON_POWER: return icon_mask_power;
    case ICON_REBOOT: return icon_mask_reboot;
    default: return 0;
    }
}
