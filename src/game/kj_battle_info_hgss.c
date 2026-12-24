/*
 * kj_battle_info_hgss.c: stat changes and turns left, in the battle's message
 * box, for HeartGold. The engine writes the pages from the facts found here.
 */

#include <nitro_port_cheats.h>

#include "global.h"

#include "constants/battle.h"
#include "constants/message_tags.h"
#include "constants/pokemon.h"
#include "msgdata/msg/msg_0197.h"

#include "battle/battle.h"
#include "battle/battle_system.h"

#include "bg_window.h"
#include "heap.h"
#include "pm_string.h"
#include "text.h"

/* The question is another one in these, or everyone should know the same. */
#define NO_INFO_BATTLES                                                                            \
    (BATTLE_TYPE_LINK | BATTLE_TYPE_FRONTIER | BATTLE_TYPE_TUTORIAL | BATTLE_TYPE_SAFARI |         \
     BATTLE_TYPE_PAL_PARK)

static void find_weather(const BattleContext *ctx, NitroPortBattleFacts *facts) {
    static const struct {
        u32 mask, forever;
        int weather;
    } k_weather[] = {
        {FIELD_CONDITION_RAIN_ALL, FIELD_CONDITION_RAIN_PERMANENT, NITRO_PORT_BATTLE_RAIN},
        {FIELD_CONDITION_SUN_ALL, FIELD_CONDITION_SUN_PERMANENT, NITRO_PORT_BATTLE_SUN},
        {FIELD_CONDITION_HAIL_ALL, FIELD_CONDITION_HAIL_PERMANENT, NITRO_PORT_BATTLE_HAIL},
        {FIELD_CONDITION_SANDSTORM_ALL, FIELD_CONDITION_SANDSTORM_PERMANENT,
         NITRO_PORT_BATTLE_SANDSTORM},
        {FIELD_CONDITION_FOG, FIELD_CONDITION_FOG, NITRO_PORT_BATTLE_FOG},
    };

    for (int i = 0; i < (int)NELEMS(k_weather); ++i) {
        if (ctx->fieldCondition & k_weather[i].mask) {
            facts->weather = k_weather[i].weather;
            facts->weather_turns = ctx->fieldCondition & k_weather[i].forever
                                       ? 0
                                       : (int)ctx->fieldConditionData.weatherTurns;
            return;
        }
    }
}

static void find_side(const BattleContext *ctx, int side, NitroPortBattleSide *out) {
    const SideConditionData *data = &ctx->fieldSideConditionData[side];
    const u32 mask = ctx->fieldSideConditionFlags[side];

    out->reflect = mask & SIDE_CONDITION_REFLECT ? data->reflectTurns : 0;
    out->light_screen = mask & SIDE_CONDITION_LIGHT_SCREEN ? data->lightScreenTurns : 0;
    out->safeguard = mask & SIDE_CONDITION_SAFEGUARD ? data->safeguardTurns : 0;
    out->mist = mask & SIDE_CONDITION_MIST ? data->mistTurns : 0;
    out->tailwind = (int)((mask & SIDE_CONDITION_TAILWIND) >> SIDE_CONDITION_TAILWIND_SHIFT);
    out->spikes = data->spikesLayers;
    out->toxic_spikes = data->toxicSpikesLayers;
    out->stealth_rock = (mask & SIDE_CONDITION_STEALTH_ROCKS) != 0;
}

static void find_facts(BattleSystem *system, NitroPortBattleFacts *facts) {
    const BattleContext *ctx = BattleSystem_GetBattleContext(system);

    memset(facts, 0, sizeof(*facts));
    for (int i = 0; i < BattleSystem_GetMaxBattlers(system); ++i) {
        if (ctx->battleMons[i].hp <= 0) {
            continue;
        }
        NitroPortBattler *battler = &facts->battlers[facts->battler_count++];
        const BOOL foe = BattleSystem_GetFieldSide(system, i) != 0;
        battler->side =
            foe ? NITRO_PORT_SIDE_FOE : (i == 0 ? NITRO_PORT_SIDE_PLAYER : NITRO_PORT_SIDE_ALLY);
        for (int stat = 0; stat < NITRO_PORT_STAGES; ++stat) {
            battler->stages[stat] = ctx->battleMons[i].statChanges[STAT_ATK + stat] - 6;
        }
    }
    find_weather(ctx, facts);
    facts->gravity =
        (int)((ctx->fieldCondition & FIELD_CONDITION_GRAVITY) >> FIELD_CONDITION_GRAVITY_SHIFT);
    facts->trick_room = (int)((ctx->fieldCondition & FIELD_CONDITION_TRICK_ROOM) >>
                              FIELD_CONDITION_TRICK_ROOM_SHIFT);
    find_side(ctx, 0, &facts->sides[0]);
    find_side(ctx, 1, &facts->sides[1]);
}

void NitroPort_GameBattleInfo(void *battle_system, int battler, int party_slot,
                              unsigned char *page) {
    BattleSystem *system = battle_system;
    unsigned short letters[NITRO_PORT_TEXT_MAX];
    NitroPortBattleFacts facts;

    if (!NitroPort_Cheat(NITRO_PORT_CHEAT_BATTLE_INFO) ||
        (BattleSystem_GetBattleType(system) & NO_INFO_BATTLES)) {
        return;
    }
    find_facts(system, &facts);
    if (!NitroPort_BattleInfoPage(&facts, *page, letters, NITRO_PORT_TEXT_MAX)) {
        BattleMessage question = {
            .id = msg_0197_00921,
            .tag = TAG_NICKNAME,
            .param = {battler | party_slot << 8},
        };
        *page = 0;
        BattleSystem_PrintBattleMessage(system, BattleSystem_GetMessageLoader(system), &question,
                                        TEXT_SPEED_INSTANT);
        return;
    }
    ++*page;
    Window *window = BattleSystem_GetWindow(system, 0);
    String *text = String_New(NITRO_PORT_TEXT_MAX, HEAP_ID_BATTLE);
    CopyU16ArrayToString(text, letters);
    FillWindowPixelBuffer(window, 0xFF);
    AddTextPrinterParameterized(window, 1, text, 0, 0, TEXT_SPEED_INSTANT, NULL);
    String_Delete(text);
}
