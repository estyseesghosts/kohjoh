/*
 * k3_rtc_offset_test.c: A3#12 host reproduction for kohjoh's saved RTC offset.
 *
 * Builds a real 512 KiB HGSS raw save with the decomp's own
 * Save_SysInfo_InitFromSystem (build/upstream/src/sav_system_info.c) and
 * MATH_CalcCRC16CCITT (build/upstream/lib/NitroSDK/src/math/MATH_crc.c), then
 * boots the engine's NitroPort_InitArm7Services (engine/src/compat/nitro/src/
 * port_arm7.c) against it with a fixed wall clock. The same harness and the
 * same save images must fail before the port wires kj_port.save_rtc_offset and
 * pass after it. Scratch goes under ~/scratch.
 */

#include "sav_system_info.h"

#include <nitro/math/crc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "runtime/kj_port.h"

#define SECTOR_BYTES 0x40000u
#define GENERAL_PAYLOAD 0xf618u
#define GENERAL_SIZE_FIELD 0xf628u
#define GENERAL_MAGIC 0x20060623u
#define SAVE_BYTES (2u * SECTOR_BYTES)

extern const kj_port_desc kj_port;
extern void NitroPort_InitArm7Services(void);
extern void NitroPort_RtcSetEpoch(int64_t epoch_seconds);
extern const char *PortCard_SavePath(void);

static int64_t s_owner_offset;
static MATHCRC16Table s_crc_table;
static char s_save_path[512];
static time_t s_wall;
static int64_t s_epoch;
static int s_epoch_sets;
static SysInfo s_sysinfo;
static void *s_array_base = &s_sysinfo;

/* What the real upstream sav_system_info.c needs from the NitroSDK. */
void MIi_CpuClearFast(u32 data, void *destp, u32 size) {
    (void)data;
    memset(destp, 0, size);
}

void OS_GetMacAddress(u8 *mac) {
    memset(mac, 0x09, 6);
}

void OS_GetOwnerInfo(OSOwnerInfo *info) {
    memset(info, 0, sizeof(*info));
}

s64 OS_GetOwnerRtcOffset(void) {
    return s_owner_offset;
}

void GF_RTC_CopyDateTime(RTCDate *date, RTCTime *time) {
    memset(date, 0, sizeof(*date));
    memset(time, 0, sizeof(*time));
}

s32 RTC_ConvertDateToDay(const RTCDate *date) {
    (void)date;
    return 0;
}

s64 RTC_ConvertDateTimeToSecond(const RTCDate *date, const RTCTime *time) {
    (void)date;
    (void)time;
    return 0;
}

void *SaveArray_Get(SaveData *saveData, int id) {
    (void)saveData;
    (void)id;
    return s_array_base;
}

/* What the real engine port_arm7.c needs. */
time_t __wrap_time(time_t *t) {
    if (t != NULL) {
        *t = s_wall;
    }
    return s_wall;
}

void NitroPort_RtcSetEpoch(int64_t epoch_seconds) {
    s_epoch = epoch_seconds;
    ++s_epoch_sets;
}

void PXI_Init(void) {
}

void NitroPort_SetArm7Handler(int tag, void (*handler)(int, u32, BOOL)) {
    (void)tag;
    (void)handler;
}

void NitroPort_ResetPmState(void) {
}

void NitroPort_ResetTouchState(void) {
}

void NitroPort_ResetSoundState(void) {
}

void NitroPort_HandleCard(int tag, u32 data, BOOL err) {
    (void)tag;
    (void)data;
    (void)err;
}

void NitroPort_HandleRtc(int tag, u32 data, BOOL err) {
    (void)tag;
    (void)data;
    (void)err;
}

void NitroPort_HandlePm(int tag, u32 data, BOOL err) {
    (void)tag;
    (void)data;
    (void)err;
}

void NitroPort_HandleTp(int tag, u32 data, BOOL err) {
    (void)tag;
    (void)data;
    (void)err;
}

void NitroPort_HandleSound(int tag, u32 data, BOOL err) {
    (void)tag;
    (void)data;
    (void)err;
}

const char *PortCard_SavePath(void) {
    return s_save_path;
}

void kj_port_save_defaults(const char *sd_root) {
    (void)sd_root;
}

static void put_le32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v & 0xffu);
    p[1] = (unsigned char)((v >> 8) & 0xffu);
    p[2] = (unsigned char)((v >> 16) & 0xffu);
    p[3] = (unsigned char)((v >> 24) & 0xffu);
}

static void put_le16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v & 0xffu);
    p[1] = (unsigned char)((v >> 8) & 0xffu);
}

/* Write one general sector using the game's own SysInfo initializer and CRC. */
static void fill_sector(unsigned char *image, uint32_t base, int64_t offset, uint32_t count,
                        int bad_crc) {
    unsigned char *sector = image + base;
    unsigned char *footer = sector + GENERAL_PAYLOAD;
    uint16_t crc;

    s_owner_offset = offset;
    /* Real upstream Save_SysInfo_InitFromSystem writes SysInfo.rtc_offset. */
    Save_SysInfo_InitFromSystem((SysInfo *)sector);
    crc = MATH_CalcCRC16CCITT(&s_crc_table, sector, GENERAL_PAYLOAD);
    put_le32(footer, count);
    put_le32(footer + 4, GENERAL_SIZE_FIELD);
    put_le32(footer + 8, GENERAL_MAGIC);
    put_le16(footer + 12, 0);
    put_le16(footer + 14, (uint16_t)(crc + (bad_crc ? 1u : 0u)));
}

static int write_image(const unsigned char *image) {
    FILE *file = fopen(s_save_path, "wb");

    if (file == NULL) {
        return 0;
    }
    if (fwrite(image, 1, SAVE_BYTES, file) != SAVE_BYTES || fclose(file) != 0) {
        return 0;
    }
    return 1;
}

static int check_epoch(const char *label, int64_t want) {
    if (s_epoch != want || s_epoch_sets != 1) {
        printf("FAIL %s: epoch=%lld sets=%d want=%lld\n", label, (long long)s_epoch, s_epoch_sets,
               (long long)want);
        return 0;
    }
    printf("PASS %s: epoch=%lld (wall %lld - offset %lld)\n", label, (long long)s_epoch,
           (long long)s_wall, (long long)(s_wall - s_epoch));
    return 1;
}

int main(int argc, char **argv) {
    unsigned char *image;
    int ok = 1;

    if (argc != 2) {
        fprintf(stderr, "usage: %s <scratch-save-path>\n", argv[0]);
        return 2;
    }
    snprintf(s_save_path, sizeof(s_save_path), "%s", argv[1]);
    MATHi_CRC16InitTable(&s_crc_table, MATH_CRC16_CCITT_POLY);
    image = (unsigned char *)malloc(SAVE_BYTES);
    if (image == NULL) {
        return 2;
    }
    s_wall = (time_t)1798430400; /* fixed host wall clock */

    /* Case 1: sector B has the newer save counter and a different offset. */
    memset(image, 0xff, SAVE_BYTES);
    fill_sector(image, 0u, 3 * 86400 + 5 * 3600 + 17 * 60, 41, 0);
    fill_sector(image, SECTOR_BYTES, -(2 * 86400 + 3600), 42, 0);
    if (!write_image(image)) {
        return 2;
    }
    s_epoch = 0;
    s_epoch_sets = 0;
    NitroPort_InitArm7Services();
    if (kj_port.save_rtc_offset == NULL) {
        printf("FAIL kj_port.save_rtc_offset is NULL (decoder not wired)\n");
        ok = 0;
    } else if (!check_epoch("newer sector B, positive and negative offsets",
                            s_wall - (-(2 * 86400 + 3600)))) {
        ok = 0;
    }
    /* Save_SysInfo_RTCOffsetIsMine is the game's own sign/identity check. */
    s_owner_offset = 3 * 86400 + 5 * 3600 + 17 * 60;
    s_array_base = image;
    if (!Save_SysInfo_RTCOffsetIsMine(Save_SysInfo_Get((SaveData *)NULL))) {
        printf("FAIL sector A offset did not round-trip through upstream sav_system_info.c\n");
        ok = 0;
    }
    s_owner_offset = -(2 * 86400 + 3600);
    s_array_base = image + SECTOR_BYTES;
    if (!Save_SysInfo_RTCOffsetIsMine(Save_SysInfo_Get((SaveData *)NULL))) {
        printf("FAIL sector B offset did not round-trip through upstream sav_system_info.c\n");
        ok = 0;
    }

    /* Cases 2-6 only apply when the hook is wired. */
    if (kj_port.save_rtc_offset != NULL) {
        int64_t out = 0;

        /* Case 2: wrapping counter, sector 0 (count 0) newer than 0xffffffff. */
        memset(image, 0xff, SAVE_BYTES);
        fill_sector(image, 0u, 123456, 0, 0);
        fill_sector(image, SECTOR_BYTES, -999, 0xffffffffu, 0);
        if (!write_image(image)) {
            return 2;
        }
        out = 0;
        if (!kj_port.save_rtc_offset(&out) || out != 123456) {
            printf("FAIL wrapping counter keeps sector 0: got=%lld has=%d want=123456\n",
                   (long long)out, kj_port.save_rtc_offset != NULL);
            ok = 0;
        } else {
            printf("PASS wrapping counter keeps sector 0: offset=%lld\n", (long long)out);
        }

        /* Case 3: only sector A has a valid footer. */
        memset(image, 0xff, SAVE_BYTES);
        fill_sector(image, 0u, -77, 7, 0);
        fill_sector(image, SECTOR_BYTES, 999, 8, 1);
        if (!write_image(image)) {
            return 2;
        }
        out = 0;
        if (!kj_port.save_rtc_offset(&out) || out != -77) {
            printf("FAIL one valid sector: got=%lld want=-77\n", (long long)out);
            ok = 0;
        } else {
            printf("PASS one valid sector: offset=%lld\n", (long long)out);
        }

        /* Case 4: blank chip -> hook returns false, unadjusted wall clock. */
        memset(image, 0xff, SAVE_BYTES);
        if (!write_image(image)) {
            return 2;
        }
        if (kj_port.save_rtc_offset(&out)) {
            printf("FAIL blank chip decoded %lld\n", (long long)out);
            ok = 0;
        } else {
            printf("PASS blank chip returns false\n");
        }

        /* Case 5: both footers damaged -> hook returns false. */
        fill_sector(image, 0u, 1000, 1, 1);
        fill_sector(image, SECTOR_BYTES, 2000, 2, 1);
        if (!write_image(image)) {
            return 2;
        }
        if (kj_port.save_rtc_offset(&out)) {
            printf("FAIL damaged save decoded %lld\n", (long long)out);
            ok = 0;
        } else {
            printf("PASS damaged CRC returns false\n");
        }

        /* Case 6: missing file -> hook returns false. */
        (void)remove(s_save_path);
        if (kj_port.save_rtc_offset(&out)) {
            printf("FAIL missing file decoded %lld\n", (long long)out);
            ok = 0;
        } else {
            printf("PASS missing file returns false\n");
        }
    }

    free(image);
    if (!ok) {
        printf("k3_rtc_offset_test: FAIL\n");
        return 1;
    }
    printf("k3_rtc_offset_test: PASS\n");
    return 0;
}
