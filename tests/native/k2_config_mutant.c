/* Pre-K2 in-place config writer: the defect reproduction for A3#12.
 * Linked in place of src/game/kj_settings_hgss.c so the same host test shows
 * a torn write landing on the old path without the atomic writer.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "kj_settings_hgss.h"

bool kj_port_config_write(const char *path, const char *text, size_t length) {
    FILE *f = fopen(path, "wb");
    bool ok;

    if (f == NULL) {
        return false;
    }
    ok = fwrite(text, 1, length, f) == length;
    return fclose(f) == 0 && ok;
}

void kj_port_save_defaults(const char *sd_root) {
    (void)sd_root;
}
