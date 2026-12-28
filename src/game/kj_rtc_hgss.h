#ifndef KJ_GAME_KJ_RTC_HGSS_H
#define KJ_GAME_KJ_RTC_HGSS_H

#include <stdbool.h>
#include <stdint.h>

/* Decode the HGSS save's "clock was changed" offset for kj_port.save_rtc_offset.
 * The result is in seconds, host wall clock minus the game's clock, matching
 * NVRAMConfigOption.rtcOffset / SysInfo.rtc_offset. Returns false when the save
 * is absent, blank, damaged or undecodable. */
bool kj_hgss_save_rtc_offset(int64_t *out_seconds);

#endif
