#ifndef KJ_GAME_KJ_SETTINGS_HGSS_H
#define KJ_GAME_KJ_SETTINGS_HGSS_H

#include <stdbool.h>
#include <stddef.h>

/* Writes a complete port-owned config file through a .new temporary and
 * replacement, like the engine's state.c and cheats.txt writers. Returns false
 * and leaves the old path intact if any write, flush, sync or rename fails. */
bool kj_port_config_write(const char *path, const char *text, size_t length);

/* Applies kohjoh's save defaults for both editions: automatic rotating backups
 * are on unless the player explicitly sets save_backups = off in
 * <sd_root>/cheats/cheats.txt. Called from kj_port.start once the engine has
 * loaded cheats.txt. */
void kj_port_save_defaults(const char *sd_root);

#endif
