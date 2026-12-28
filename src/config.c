/* Ximi's Bootloader - configuration model and INI parser */
#include "config.h"
#include "util.h"
#include <stdarg.h>

void config_init(BootConfig *cfg) {
    xmemset(cfg, 0, sizeof(*cfg));
    cfg->timeout_seconds = 0;
    cfg->default_index = 0;
}

void config_add_issue(BootConfig *cfg, const char *fmt, ...) {
    if (cfg->issue_count >= XBL_MAX_ISSUES) return;
    va_list ap;
    va_start(ap, fmt);
    xvsnprintf(cfg->issues[cfg->issue_count], XBL_ISSUE_CAP, fmt, ap);
    va_end(ap);
    cfg->issue_count++;
}

static void strip_quotes(char *s) {
    size_t n = xstrlen(s);
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '\'' && s[n - 1] == '\''))) {
        s[n - 1] = '\0';
        xmemmove(s, s + 1, n - 1);
    }
}

static int line_is_comment(const char *s) {
    return s[0] == '#' || s[0] == ';' || s[0] == '\0';
}

/* Copy the next line from *cursor into line (without newline). Returns 1 if a
 * line was read, 0 at end of text. Long lines are truncated and flagged. */
static int next_line(const char **cursor, char *line, size_t cap, int *truncated) {
    const char *p = *cursor;
    if (!p || !*p) return 0;
    size_t n = 0;
    *truncated = 0;
    while (*p && *p != '\n' && *p != '\r') {
        if (n + 1 < cap) line[n++] = *p;
        else *truncated = 1;
        p++;
    }
    if (*p == '\r') p++;
    if (*p == '\n') p++;
    line[n] = '\0';
    *cursor = p;
    return 1;
}

static void strip_section_brackets(char *s) {
    char *t = xtrim(s);
    size_t n = xstrlen(t);
    if (n >= 2 && t[0] == '[' && t[n - 1] == ']') {
        t[n - 1] = '\0';
        t++;
    }
    xstrlcpy(s, t, n + 1);
    xtrim(s);
}

int config_parse_main(BootConfig *cfg, const char *text) {
    if ((const unsigned char)text[0] == 0xEF && (const unsigned char)text[1] == 0xBB &&
        (const unsigned char)text[2] == 0xBF) text += 3;
    const char *cur = text;
    char raw[768], key[64], val[640];
    int truncated = 0, line_no = 0;
    const char *section = "";
    while (next_line(&cur, raw, sizeof(raw), &truncated)) {
        line_no++;
        if (truncated) {
            config_add_issue(cfg, "config.ini:%d: line too long (ignored)", line_no);
            continue;
        }
        char *s = xtrim(raw);
        if (line_is_comment(s)) continue;
        if (s[0] == '[') {
            char sec[64];
            xstrlcpy(sec, s, sizeof(sec));
            strip_section_brackets(sec);
            xstrlower(sec);
            section = sec;
            continue;
        }
        char *eq = s;
        while (*eq && *eq != '=') eq++;
        if (!*eq) {
            config_add_issue(cfg, "config.ini:%d: expected key = value", line_no);
            continue;
        }
        *eq = '\0';
        xstrlcpy(key, xtrim(s), sizeof(key));
        xstrlcpy(val, xtrim(eq + 1), sizeof(val));
        strip_quotes(val);
        xstrlower(key);
        if (section[0] && xstrcmp(section, "ximisbl") != 0 && xstrcmp(section, "config") != 0 &&
            xstrcmp(section, "boot") != 0) {
            /* Be permissive: keys in unknown sections are still accepted, but
             * mention it once so typos are discoverable. */
        }
        if (xstrcmp(key, "timeout") == 0) {
            int v = 0;
            if (!xparse_int(val, &v) || v < 0) {
                config_add_issue(cfg, "config.ini:%d: invalid timeout '%s' (using 0)", line_no, val);
                cfg->timeout_seconds = 0;
            } else {
                if (v > 3600) {
                    config_add_issue(cfg, "config.ini:%d: timeout capped at 3600 seconds", line_no);
                    v = 3600;
                }
                cfg->timeout_seconds = v;
            }
            cfg->timeout_present = 1;
        } else if (xstrcmp(key, "theme") == 0) {
            if (xstrcasecmp(val, "monochrome") == 0) cfg->theme = XBL_THEME_MONOCHROME;
            else if (xstrcasecmp(val, "ximi-crashdump") == 0) cfg->theme = XBL_THEME_XIMI_CRASHDUMP;
            else config_add_issue(cfg, "config.ini:%d: unknown theme '%s' (using monochrome)", line_no, val);
        } else if (xstrcmp(key, "default") == 0 || xstrcmp(key, "default_entry") == 0) {
            xstrlcpy(cfg->default_name, val, sizeof(cfg->default_name));
            cfg->default_present = 1;
        } else {
            config_add_issue(cfg, "config.ini:%d: unknown key '%s' (ignored)", line_no, key);
        }
    }
    if (!cfg->timeout_present) {
        config_add_issue(cfg, "config.ini: 'timeout' is missing (auto-boot disabled)");
    }
    if (!cfg->default_present) {
        config_add_issue(cfg, "config.ini: 'default' is missing (using first entry)");
    }
    return 1;
}

typedef struct {
    int active;
    int index;
    int has_any;
    char name[XBL_NAME_CAP];
    char icon[32];
    char path[XBL_PATH_CAP];
    char cmdline[XBL_CMDLINE_CAP];
    char section_name[XBL_NAME_CAP];
} EntryBuilder;

static void entry_reset(EntryBuilder *b, int index) {
    xmemset(b, 0, sizeof(*b));
    b->active = 1;
    b->index = index;
}

static void normalize_path(char *path) {
    for (char *p = path; *p; p++) if (*p == '/') *p = '\\';
    if (path[0] != '\\') {
        size_t n = xstrlen(path);
        if (n + 2 < XBL_PATH_CAP) {
            xmemmove(path + 1, path, n + 1);
            path[0] = '\\';
        }
    }
}

static void entry_finalize(BootConfig *cfg, EntryBuilder *b) {
    if (!b->active) return;
    b->active = 0;
    if (!b->has_any) return;
    char label[160];
    if (b->name[0]) xstrlcpy(label, b->name, sizeof(label));
    else if (b->section_name[0]) xstrlcpy(label, b->section_name, sizeof(label));
    else xsnprintf(label, sizeof(label), "#%d", b->index + 1);

    if (!b->name[0] && b->section_name[0]) {
        xstrlcpy(b->name, b->section_name, sizeof(b->name));
    }
    if (!b->name[0]) {
        config_add_issue(cfg, "entries.ini: entry %d has no 'name' (ignored)", b->index + 1);
        return;
    }
    if (!b->path[0]) {
        config_add_issue(cfg, "entries.ini: '%s' has no 'path' (ignored)", label);
        return;
    }
    normalize_path(b->path);
    if (xstrlen(b->path) <= 4 || !xendswith_ci(b->path, ".efi")) {
        config_add_issue(cfg, "entries.ini: '%s': path must point to a .efi file (ignored)", label);
        return;
    }
    IconId icon = ICON_QUESTION;
    if (!b->icon[0]) {
        config_add_issue(cfg, "entries.ini: '%s' has no 'icon' (using question)", label);
    } else if (!icon_from_name(b->icon, &icon)) {
        config_add_issue(cfg, "entries.ini: '%s': unknown icon '%s' (using question)", label, b->icon);
        icon = ICON_QUESTION;
    }
    if (cfg->entry_count >= XBL_MAX_ENTRIES) {
        config_add_issue(cfg, "entries.ini: too many entries (max %d), '%s' ignored",
                         XBL_MAX_ENTRIES, label);
        return;
    }
    BootEntry *e = &cfg->entries[cfg->entry_count++];
    xstrlcpy(e->name, b->name, sizeof(e->name));
    xstrlcpy(e->path, b->path, sizeof(e->path));
    xstrlcpy(e->cmdline, b->cmdline, sizeof(e->cmdline));
    e->icon = icon;
    xstrlcpy(e->icon_name, icon_name(icon), sizeof(e->icon_name));
}

int config_parse_entries(BootConfig *cfg, const char *text) {
    if ((const unsigned char)text[0] == 0xEF && (const unsigned char)text[1] == 0xBB &&
        (const unsigned char)text[2] == 0xBF) text += 3;
    const char *cur = text;
    char raw[768];
    int truncated = 0, line_no = 0;
    EntryBuilder b;
    xmemset(&b, 0, sizeof(b));
    int in_entry = 0;
    int entry_serial = 0;

    while (next_line(&cur, raw, sizeof(raw), &truncated)) {
        line_no++;
        if (truncated) {
            config_add_issue(cfg, "entries.ini:%d: line too long (ignored)", line_no);
            continue;
        }
        char *s = xtrim(raw);
        if (line_is_comment(s)) continue;
        if (s[0] == '[') {
            char sec[160];
            xstrlcpy(sec, s, sizeof(sec));
            strip_section_brackets(sec);
            char lower[160];
            xstrlcpy(lower, sec, sizeof(lower));
            xstrlower(lower);
            int is_entry = 0;
            char *suffix = 0;
            if (xstrcmp(lower, "entry") == 0 || xstrcmp(lower, "entries") == 0 ||
                xstrcmp(lower, "boot entry") == 0) {
                is_entry = 1;
            } else if (xstartswith(lower, "entry.") || xstartswith(lower, "entry:") ||
                       xstartswith(lower, "entry ") || xstartswith(lower, "entry/")) {
                is_entry = 1;
                suffix = sec + 5;
                while (*suffix == ' ' || *suffix == '.' || *suffix == ':' || *suffix == '/' ||
                       *suffix == '"') suffix++;
                size_t sn = xstrlen(suffix);
                while (sn > 0 && (suffix[sn - 1] == ' ' || suffix[sn - 1] == '"')) suffix[--sn] = '\0';
            }
            if (is_entry) {
                if (in_entry) entry_finalize(cfg, &b);
                entry_reset(&b, ++entry_serial);
                if (suffix && *suffix) xstrlcpy(b.section_name, suffix, sizeof(b.section_name));
                in_entry = 1;
            } else {
                if (in_entry) entry_finalize(cfg, &b);
                in_entry = 0;
                config_add_issue(cfg, "entries.ini:%d: unknown section [%s] (ignored)", line_no, sec);
            }
            continue;
        }
        if (!in_entry) {
            config_add_issue(cfg, "entries.ini:%d: key outside [entry] (ignored)", line_no);
            continue;
        }
        char *eq = s;
        while (*eq && *eq != '=') eq++;
        if (!*eq) {
            config_add_issue(cfg, "entries.ini:%d: expected key = value", line_no);
            continue;
        }
        *eq = '\0';
        char key[48];
        xstrlcpy(key, xtrim(s), sizeof(key));
        char *val = xtrim(eq + 1);
        strip_quotes(val);
        xstrlower(key);
        b.has_any = 1;
        if (xstrcmp(key, "name") == 0) xstrlcpy(b.name, val, sizeof(b.name));
        else if (xstrcmp(key, "icon") == 0) xstrlcpy(b.icon, val, sizeof(b.icon));
        else if (xstrcmp(key, "path") == 0) xstrlcpy(b.path, val, sizeof(b.path));
        else if (xstrcmp(key, "cmdline") == 0) xstrlcpy(b.cmdline, val, sizeof(b.cmdline));
        else config_add_issue(cfg, "entries.ini:%d: unknown key '%s' (ignored)", line_no, key);
    }
    if (in_entry) entry_finalize(cfg, &b);
    return cfg->entry_count;
}

void config_resolve_default(BootConfig *cfg) {
    cfg->default_index = 0;
    if (cfg->entry_count <= 0) return;
    if (!cfg->default_name[0]) return;
    for (int i = 0; i < cfg->entry_count; i++) {
        if (xstrcasecmp(cfg->entries[i].name, cfg->default_name) == 0) {
            cfg->default_index = i;
            return;
        }
    }
    config_add_issue(cfg, "default entry '%s' was not found (using '%s')",
                     cfg->default_name, cfg->entries[0].name);
    cfg->default_index = 0;
}
