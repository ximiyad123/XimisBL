/* Ximi's Bootloader - configuration model and INI parser */
#ifndef XIMI_CONFIG_H
#define XIMI_CONFIG_H

#include "icons.h"
#include <stddef.h>

#define XBL_MAX_ENTRIES 24
#define XBL_MAX_ISSUES 20
#define XBL_NAME_CAP 96
#define XBL_PATH_CAP 256
#define XBL_CMDLINE_CAP 384
#define XBL_ISSUE_CAP 192

#define XBL_CONFIG_DIR L"\\XimisBL"
#define XBL_CONFIG_PATH L"\\XimisBL\\config.ini"
#define XBL_ENTRIES_PATH L"\\XimisBL\\entries.ini"

typedef struct {
    char name[XBL_NAME_CAP];
    IconId icon;
    char icon_name[16];
    char path[XBL_PATH_CAP];
    char cmdline[XBL_CMDLINE_CAP];
} BootEntry;

/* Hardcoded theme presets (config.ini "theme"). */
enum { XBL_THEME_MONOCHROME, XBL_THEME_XIMI_CRASHDUMP };

typedef struct {
    /* From config.ini */
    int theme;
    int timeout_seconds;
    char default_name[XBL_NAME_CAP];
    int timeout_present;
    int default_present;

    /* From entries.ini */
    BootEntry entries[XBL_MAX_ENTRIES];
    int entry_count;
    int default_index;

    /* Non-fatal notices shown on the Information page. */
    char issues[XBL_MAX_ISSUES][XBL_ISSUE_CAP];
    int issue_count;
} BootConfig;

void config_init(BootConfig *cfg);
void config_add_issue(BootConfig *cfg, const char *fmt, ...);
/* Parse config.ini text. Returns 1 if the file content itself is usable. */
int config_parse_main(BootConfig *cfg, const char *text);
/* Parse entries.ini text. Returns number of valid entries. */
int config_parse_entries(BootConfig *cfg, const char *text);
/* Resolve cfg->default_index from cfg->default_name. */
void config_resolve_default(BootConfig *cfg);

#endif /* XIMI_CONFIG_H */
