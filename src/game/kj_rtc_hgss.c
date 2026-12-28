/*
 * kj_rtc_hgss.c: the K3 remainder, an RTC offset snapshot from the HGSS save.
 *
 * The engine calls kj_port.save_rtc_offset once at boot, before NitroMain,
 * when PortCard_SavePath() already names the 512 KiB raw save the engine's
 * SaveStore loaded. HGSS's SysInfo (include/sav_system_info.h:18) begins each
 * 256 KiB general sector; its first field, s64 rtc_offset, is copied from
 * OS_GetOwnerRtcOffset() by Save_SysInfo_InitFromSystem
 * (src/sav_system_info.c:29-32) on new-game setup and on Continue when the
 * console's MAC or offset changed (src/overlay_36.c:154-186). The value is
 * seconds of wall clock minus the game's clock: the B2W2 decomp's
 * getSeconds() subtracts it from RTC_ConvertDateTimeToSecond
 * (Black-And-White-2-3DS/src/system/battlematch_savedata.c:97-101), which is
 * the same sign as the engine's epoch = time(NULL) - offset_seconds
 * (engine/src/compat/nitro/src/port_arm7.c:34-40).
 *
 * Sector choice mirrors upstream Save_GetSaveFilesStatus: the general chunk's
 * footer at sector + 0xF618 must carry size 0xF628, magic 0x20060623, slot 0
 * and CRC-16 CCITT over the 0xF618 payload, and the sector with the newer
 * 32-bit wrapping save counter wins, with sector 0 winning ties
 * (src/save.c:344-368, 385-428; src/math_util.c:223-225;
 * lib/NitroSDK/src/math/MATH_crc.c:42-50,147-151). The constants and CRC
 * match the engine's own read-only validator in
 * engine/src/compat/nitro/src/port_card.c:43-48,145-177. This is a decoder
 * over that existing save path, not a second save backend.
 */

#include "kj_rtc_hgss.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Defined in engine/src/compat/nitro/src/port_card.c:636 and declared in
 * engine/src/compat/nitro/src/port_save_backup.h. Declared here because
 * src/game is compiled without engine/src/compat/nitro/src on its include
 * path. */
extern const char *PortCard_SavePath(void);

#define SAVE_SECTOR_BYTES 0x40000u
#define GENERAL_PAYLOAD_BYTES 0xf618u
#define GENERAL_FOOTER_BYTES 16u
#define GENERAL_SIZE_FIELD 0xf628u
#define GENERAL_CHUNK_MAGIC 0x20060623u
#define SYSINFO_RTC_OFFSET 0u /* SAVE_SYSINFO is chunk 0; rtc_offset is its first field */

typedef struct {
    bool valid;
    uint32_t count;
    int64_t offset;
} general_sector;

static uint32_t read_le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static uint16_t read_le16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8);
}

static int64_t read_le64(const unsigned char *p) {
    return (int64_t)read_le32(p) | (int64_t)read_le32(p + 4) << 32;
}

static uint16_t crc16_ccitt_byte(uint16_t crc, unsigned char byte) {
    crc ^= (uint16_t)byte << 8;
    for (int bit = 0; bit < 8; ++bit) {
        crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                              : (uint16_t)(crc << 1);
    }
    return crc;
}

/* Wrapping 32-bit comparison from upstream SaveCounterCompare (src/save.c:385). */
static int newer_count(uint32_t a, uint32_t b) {
    if (a == 0xffffffffu && b == 0u) {
        return -1;
    }
    if (a == 0u && b == 0xffffffffu) {
        return 1;
    }
    return (a > b) ? 1 : -((a < b) ? 1 : 0);
}

static bool read_general_sector(FILE *file, uint32_t base, general_sector *out) {
    unsigned char buffer[4096];
    unsigned char footer[GENERAL_FOOTER_BYTES];
    size_t remaining = GENERAL_PAYLOAD_BYTES;
    uint16_t crc = 0xffffu;
    bool first = true;
    int64_t offset = 0;

    out->valid = false;
    if (fseek(file, (long)(base + SYSINFO_RTC_OFFSET), SEEK_SET) != 0) {
        return false;
    }
    while (remaining != 0u) {
        size_t want = remaining < sizeof(buffer) ? remaining : sizeof(buffer);

        if (fread(buffer, 1, want, file) != want) {
            return false;
        }
        if (first) {
            offset = read_le64(buffer);
            first = false;
        }
        for (size_t i = 0; i < want; ++i) {
            crc = crc16_ccitt_byte(crc, buffer[i]);
        }
        remaining -= want;
    }
    if (fread(footer, 1, sizeof(footer), file) != sizeof(footer)) {
        return false;
    }
    if (read_le32(footer + 4) != GENERAL_SIZE_FIELD ||
        read_le32(footer + 8) != GENERAL_CHUNK_MAGIC ||
        read_le16(footer + 12) != 0u ||
        crc != read_le16(footer + 14)) {
        return false;
    }
    out->count = read_le32(footer);
    out->offset = offset;
    out->valid = true;
    return true;
}

bool kj_hgss_save_rtc_offset(int64_t *out_seconds) {
    const char *path;
    FILE *file;
    general_sector sector[2];
    const general_sector *chosen;

    if (out_seconds == NULL) {
        return false;
    }
    path = PortCard_SavePath();
    if (path == NULL || *path == '\0') {
        return false;
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    (void)read_general_sector(file, 0u, &sector[0]);
    (void)read_general_sector(file, SAVE_SECTOR_BYTES, &sector[1]);
    (void)fclose(file);

    if (sector[0].valid && sector[1].valid) {
        chosen = newer_count(sector[0].count, sector[1].count) >= 0 ? &sector[0]
                                                                    : &sector[1];
    } else if (sector[0].valid) {
        chosen = &sector[0];
    } else if (sector[1].valid) {
        chosen = &sector[1];
    } else {
        return false;
    }
    *out_seconds = chosen->offset;
    return true;
}
