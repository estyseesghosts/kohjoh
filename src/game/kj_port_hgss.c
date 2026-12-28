/*
 * kj_port_hgss.c: HeartGold and SoulSilver, as the engine sees them.
 *
 * Cartridge-header values and the fixed MAC address follow hgss-3ds
 * (hgss/game/app/heartgold.c @ a26c003, GPL-3.0).
 */
#include "kj_port.h"
#include "kj_rtc_hgss.h"
#include "kj_settings_hgss.h"

#if defined(SOULSILVER)
#define EDITION "soulsilver"
#define ROM_TITLE "POKEMON SS"
#define ROM_GAME_CODE {'I', 'P', 'G', 'E'}
#else
#define EDITION "heartgold"
#define ROM_TITLE "POKEMON HG"
#define ROM_GAME_CODE {'I', 'P', 'K', 'E'}
#endif

static void start(const char *sd_root) {
    kj_port_save_defaults(sd_root);
}

const kj_port_desc kj_port = {
    .name = "kohjoh",
    .sd_root = "sdmc:/3ds/kohjoh",
    .forwarder_prefix = "kohjoh-forwarder:restore=",
    .edition = EDITION,
    .pack_build_id = EDITION "-nitrofs-1",
    .rom_title = ROM_TITLE,
    .rom_game_code = ROM_GAME_CODE,
    .rom_version = 0,
    .mac_address = {0x00, 0x09, 0xBF, 0x48, 0x47, 0x53},
    .wide_battle_gauges = true,
    .start = start,
    .save_rtc_offset = kj_hgss_save_rtc_offset,
};
