/*
 * kj_settings_hgss.c: kohjoh's save defaults and atomic config writes.
 *
 * P2's two-generation SaveStore already owns the save itself in the engine
 * (port_card.c, port_save_import.c, port_save_backup.c). Its automatic backup
 * asks NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS), which the engine's
 * cheats.txt loader leaves off when no line mentions it. D2 makes that default
 * on: after kj_cheats_load, kj_port.start calls kj_port_save_defaults to set
 * the switch and, when no explicit setting exists, add save_backups = on to
 * cheats.txt with a complete-file write. Keeping the line in the file means
 * later menu edits and reloads see the same default instead of turning backups
 * back off, and save_backups = off stays the opt-out.
 *
 * Coffeepot ctr/engineering/filesystem-and-saves.md documents that libctru's
 * rename can fall back to delete-then-rename and is not crash-safe across
 * power loss. The temporary-plus-rename pattern here follows the engine's
 * state.c/cheats.txt pattern: the old path is never written in place, so a
 * torn write cannot leave a half-written config at the old path.
 */

#include "kj_settings_hgss.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The DS-side build adds engine/src/runtime to the include path, not
 * engine/src, so these mirror the fixed-width declarations in
 * engine/src/app/cheats.h. tests/native/k2_save_settings_test.c checks the
 * layout against the real header so this boundary cannot drift silently. */
#define KJ_CHEATS_MAX 96
#define KJ_CHEAT_NAME_MAX 31

typedef struct {
    struct {
        char name[KJ_CHEAT_NAME_MAX + 1];
        bool on;
    } cheats[KJ_CHEATS_MAX];
    int count;
    unsigned rejected;
} kj_cheats_list_port;

void NitroPort_Log(const char *fmt, ...);
int kj_cheats_find_switch(const char *name);
void kj_cheats_set_switch(int index, bool on);
void kj_cheats_parse(const char *text, size_t length, kj_cheats_list_port *list);
char *kj_cheats_edit(const char *text, size_t length, const char *name, bool on,
                     size_t *new_length);

/* Same cap as kj_cheats_load in engine/src/app/cheats.c. */
#define CONFIG_MAX_FILE 8192u
#define ROOM_FOR_DEFAULT 32u
#define BACKUP_SWITCH "save_backups"

bool kj_port_config_write(const char *path, const char *text, size_t length) {
    char temp[260];
    FILE *file;
    bool ok;

    if (path == NULL || text == NULL ||
        snprintf(temp, sizeof(temp), "%s.new", path) >= (int)sizeof(temp)) {
        return false;
    }

    file = fopen(temp, "wb");
    if (file == NULL) {
        return false;
    }
    ok = fwrite(text, 1, length, file) == length && fflush(file) == 0 && fsync(fileno(file)) == 0;
    if (fclose(file) != 0) {
        ok = false;
    }
    if (!ok) {
        (void)remove(temp);
        return false;
    }

    /* libctru's rename deletes an existing target before renaming, so try the
     * single-step replacement first and fall back to the explicit remove. */
    if (rename(temp, path) != 0) {
        if (remove(path) != 0 && errno != ENOENT) {
            (void)remove(temp);
            return false;
        }
        if (rename(temp, path) != 0) {
            (void)remove(temp);
            return false;
        }
    }
    return true;
}

static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static char *read_file(const char *path, size_t limit, size_t *length) {
    FILE *file = fopen(path, "rb");
    char *text;
    bool failed;

    if (file == NULL) {
        return NULL;
    }
    text = malloc(limit + 1);
    if (text == NULL) {
        (void)fclose(file);
        return NULL;
    }
    *length = fread(text, 1, limit + 1, file);
    failed = ferror(file) != 0 || *length > limit;
    (void)fclose(file);
    if (failed) {
        free(text);
        NitroPort_Log("[save] %s can't be read, or is over %u bytes", path, (unsigned)limit);
        return NULL;
    }
    return text;
}

/* Mirrors the engine's read_config: a complete .new left by an interrupted
 * write is used when cheats.txt is missing or damaged. */
static char *read_config(const char *path, size_t limit, size_t *length) {
    char other[260];

    char *text = read_file(path, limit, length);
    if (text != NULL) {
        return text;
    }
    if (snprintf(other, sizeof(other), "%s.new", path) >= (int)sizeof(other)) {
        return NULL;
    }
    return read_file(other, limit, length);
}

static bool states_backups_off(const kj_cheats_list_port *list) {
    for (int i = 0; i < list->count; ++i) {
        if (strcmp(list->cheats[i].name, BACKUP_SWITCH) == 0) {
            return !list->cheats[i].on;
        }
    }
    return false;
}

static bool states_backups_on(const kj_cheats_list_port *list) {
    for (int i = 0; i < list->count; ++i) {
        if (strcmp(list->cheats[i].name, BACKUP_SWITCH) == 0) {
            return list->cheats[i].on;
        }
    }
    return false;
}

void kj_port_save_defaults(const char *sd_root) {
    char folder[160], path[200];
    size_t length = 0, new_length = 0;
    kj_cheats_list_port list;
    int index = kj_cheats_find_switch(BACKUP_SWITCH);
    bool live, write_default;

    if (sd_root == NULL || index < 0) {
        NitroPort_Log("[save] automatic backups: no %s switch available", BACKUP_SWITCH);
        return;
    }
    if (snprintf(folder, sizeof(folder), "%s/cheats", sd_root) >= (int)sizeof(folder) ||
        snprintf(path, sizeof(path), "%s/cheats.txt", folder) >= (int)sizeof(path)) {
        NitroPort_Log("[save] cheats path is too long; automatic backups on for this session");
        kj_cheats_set_switch(index, true);
        return;
    }
    if (mkdir(folder, 0777) != 0 && errno != EEXIST) {
        NitroPort_Log("[save] cannot create %s (errno %d)", folder, errno);
    }

    live = file_exists(path);
    char *text = read_config(path, CONFIG_MAX_FILE, &length);
    if (text != NULL) {
        kj_cheats_parse(text, length, &list);
        if (states_backups_off(&list)) {
            NitroPort_Log("[save] automatic backups off (%s = off)", BACKUP_SWITCH);
            free(text);
            return;
        }
    }

    /* The default applies to this session even if cheats.txt cannot be
     * updated (read-only card, full SD, or a .new copy that is still there). */
    kj_cheats_set_switch(index, true);
    write_default = text == NULL || !live || !states_backups_on(&list);
    if (write_default && (text == NULL || length <= CONFIG_MAX_FILE - ROOM_FOR_DEFAULT)) {
        char *edited =
            kj_cheats_edit(text != NULL ? text : "", length, BACKUP_SWITCH, "on", &new_length);
        if (edited != NULL) {
            if (new_length <= CONFIG_MAX_FILE && !kj_port_config_write(path, edited, new_length)) {
                NitroPort_Log("[save] could not write %s; automatic backups on for this session",
                              path);
            }
            free(edited);
        }
    } else if (write_default) {
        NitroPort_Log("[save] %s is over %u bytes; automatic backups on for this session", path,
                      (unsigned)CONFIG_MAX_FILE);
    }
    free(text);
    NitroPort_Log("[save] automatic backups on by default");
}
