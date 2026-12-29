/* Host regression for K2's save defaults and atomic config writes.
 * Compiled with the real engine/src/app/cheats.c and src/game/kj_settings_hgss.c;
 * only the Lua and script-state dependencies are stubbed. The mutant build
 * links tests/native/k2_config_mutant.c instead of the production writer and
 * must fail the torn-write reproduction (A3#12).
 */

#include <assert.h>
#include <errno.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "app/cheats.h"
#include "cheats/scripts.h"
#include "cheats/state.h"
#include "kj_settings_hgss.h"
#include <nitro_port_cheats.h>

/* The DS-side build has no -I engine/src, so kj_settings_hgss.c mirrors the
 * cheats API's fixed-width declarations. Pin that mirror to the real header. */
#define K2_CHEATS_MAX 96
#define K2_CHEAT_NAME_MAX 31

typedef struct {
    struct {
        char name[K2_CHEAT_NAME_MAX + 1];
        bool on;
    } cheats[K2_CHEATS_MAX];
    int count;
    unsigned rejected;
} kj_cheats_list_port;

_Static_assert(sizeof(kj_cheats_list_port) == sizeof(kj_cheats_list),
               "port's mirrored cheats list disagrees with engine/src/app/cheats.h");
_Static_assert(offsetof(kj_cheats_list_port, count) == offsetof(kj_cheats_list, count),
               "port's mirrored cheats list has a different count offset");
_Static_assert(offsetof(kj_cheats_list_port, rejected) == offsetof(kj_cheats_list, rejected),
               "port's mirrored cheats list has a different rejected offset");

/* ------------------------------------------------- engine stubs */

void NitroPort_Log(const char *fmt, ...) {
    (void)fmt;
}

void kj_log(const char *fmt, ...) {
    (void)fmt;
}

bool kj_scripts_open(const kj_scripts_config *config) {
    (void)config;
    return false;
}

bool kj_scripts_run(const char *name, const char *source, size_t length, const char *settings,
                    size_t settings_length) {
    (void)name;
    (void)source;
    (void)length;
    (void)settings;
    (void)settings_length;
    return false;
}

size_t kj_scripts_keep(uint8_t *out, size_t size) {
    (void)out;
    (void)size;
    return 0;
}

void kj_scripts_restore(const uint8_t *data, size_t length) {
    (void)data;
    (void)length;
}

void kj_scripts_close(void) {
}

bool kj_scripts_touched_switch(int index) {
    (void)index;
    return false;
}

bool kj_state_open(const char *path) {
    (void)path;
    return true;
}

kj_state_match kj_state_find(const kj_state_key *key, const uint8_t **data, size_t *length) {
    (void)key;
    *data = NULL;
    *length = 0;
    return KJ_STATE_NONE;
}

bool kj_state_store(const kj_state_key *key, const uint8_t *data, size_t length) {
    (void)key;
    (void)data;
    (void)length;
    return true;
}

void kj_state_close(void) {
}

void NitroPort_CheatForget(void) {
}

/* ------------------------------------------------- fault injection */

enum fault_mode {
    FAULT_NONE,
    FAULT_TORN_WRITE,
    FAULT_DIE_BEFORE_REPLACE,
};

static enum fault_mode s_fault = FAULT_NONE;
static jmp_buf s_death;

size_t __real_fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream);

size_t __wrap_fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream) {
    if (s_fault == FAULT_TORN_WRITE && size == 1 && nmemb > 5) {
        return __real_fwrite(ptr, 1, 5, stream);
    }
    return __real_fwrite(ptr, size, nmemb, stream);
}

int __real_rename(const char *old, const char *old_new);

int __wrap_rename(const char *old, const char *old_new) {
    if (s_fault == FAULT_DIE_BEFORE_REPLACE) {
        longjmp(s_death, 1);
    }
    return __real_rename(old, old_new);
}

/* ------------------------------------------------- helpers */

static void path_join(char *out, size_t size, const char *dir, const char *leaf) {
    const int n = snprintf(out, size, "%s/%s", dir, leaf);
    assert(n > 0 && (size_t)n < size);
}

static void mkdir_at(const char *path) {
    assert(mkdir(path, 0777) == 0 || errno == EEXIST);
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(text, 1, strlen(text), f) == strlen(text));
    assert(fclose(f) == 0);
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    char *out;
    long size;

    assert(f != NULL);
    assert(fseek(f, 0, SEEK_END) == 0);
    size = ftell(f);
    assert(size >= 0);
    assert(fseek(f, 0, SEEK_SET) == 0);
    out = malloc((size_t)size + 1);
    assert(out != NULL);
    assert(fread(out, 1, (size_t)size, f) == (size_t)size);
    out[size] = '\0';
    assert(fclose(f) == 0);
    return out;
}

static bool exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static bool contains(const char *text, const char *needle) {
    return strstr(text, needle) != NULL;
}

static void default_on(const char *root, const char *edition) {
    char dir[256], cheats[280], path[320];
    kj_cheats_list changes = {0};
    char *text;

    path_join(dir, sizeof(dir), root, edition);
    mkdir_at(dir);
    path_join(cheats, sizeof(cheats), dir, "cheats");
    mkdir_at(cheats);
    path_join(path, sizeof(path), cheats, "cheats.txt");

    kj_cheats_load(cheats, edition, 1);
    /* Baseline reproduced: without defaults the engine leaves backups off. */
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS) == 0);

    kj_port_save_defaults(dir);
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS) == 1);
    text = read_file(path);
    assert(contains(text, "save_backups = on"));
    assert(!contains(text, "fast_text = on"));
    free(text);

    /* A reload or a menu edit must not turn backups back off. */
    kj_cheats_load(cheats, edition, 2);
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS) == 1);
    strcpy(changes.cheats[0].name, "fast_text");
    changes.cheats[0].on = true;
    changes.count = 1;
    assert(kj_cheats_change(&changes));
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_FAST_TEXT) == 1);
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS) == 1);
    printf("PASS %s: auto-backups on by default, survives reload and menu edit\n", edition);
}

static void opt_out(const char *root) {
    char dir[256], cheats[280], path[320];
    const char *initial = "# comment\nfast_text = on\nsave_backups = off\n";
    char *text;

    path_join(dir, sizeof(dir), root, "optout");
    mkdir_at(dir);
    path_join(cheats, sizeof(cheats), dir, "cheats");
    mkdir_at(cheats);
    path_join(path, sizeof(path), cheats, "cheats.txt");
    write_file(path, initial);

    kj_cheats_load(cheats, "heartgold", 1);
    kj_port_save_defaults(dir);
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_SAVE_BACKUPS) == 0);
    assert(NitroPort_Cheat(NITRO_PORT_CHEAT_FAST_TEXT) == 1);
    text = read_file(path);
    assert(strcmp(text, initial) == 0);
    free(text);
    printf("PASS opt-out: save_backups = off disables automatic backups\n");
}

static void atomic_config(const char *root) {
    char path[256], temp[276];
    const char *old = "old config: complete\n";
    const char *fresh = "new config: complete\n";
    char *text;

    path_join(path, sizeof(path), root, "config.txt");
    path_join(temp, sizeof(temp), root, "config.txt.new");
    write_file(path, old);

    /* A torn write to the temporary never appears at the old path. */
    s_fault = FAULT_TORN_WRITE;
    assert(!kj_port_config_write(path, fresh, strlen(fresh)));
    s_fault = FAULT_NONE;
    text = read_file(path);
    assert(strcmp(text, old) == 0);
    free(text);
    assert(!exists(temp));

    /* Power loss after the complete temp, before replacement, keeps the old. */
    s_fault = FAULT_DIE_BEFORE_REPLACE;
    if (setjmp(s_death) == 0) {
        (void)kj_port_config_write(path, fresh, strlen(fresh));
        assert(0);
    }
    s_fault = FAULT_NONE;
    text = read_file(path);
    assert(strcmp(text, old) == 0);
    free(text);
    assert(exists(temp));
    text = read_file(temp);
    assert(strcmp(text, fresh) == 0);
    free(text);

    assert(kj_port_config_write(path, fresh, strlen(fresh)));
    text = read_file(path);
    assert(strcmp(text, fresh) == 0);
    free(text);
    assert(!exists(temp));
    printf("PASS atomic config: no half-written file at the old path\n");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    default_on(argv[1], "heartgold");
    default_on(argv[1], "soulsilver");
    opt_out(argv[1]);
    atomic_config(argv[1]);
    puts("k2_save_settings_test: PASS");
    return 0;
}
