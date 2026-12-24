/*
 * kj_events_hgss.c: the longer HeartGold and SoulSilver hooks, which the
 * patches only call.
 */

#include "global.h"

#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/weather.h"

#include "field_system.h"
#include "item.h"
#include "pokemon.h"
#include "script.h"

#include <nitro_port_cheats.h>
#include <nitro_port_menu.h>

#define STATS 6

/* -------------------------------------------------------- a new Pokemon */

static int species_value(Pokemon *mon, int value) {
    return GetMonBaseStat_HandleAlternateForm((int)GetMonData(mon, MON_DATA_SPECIES, NULL),
                                              (int)GetMonData(mon, MON_DATA_FORM, NULL), value);
}

static void ask_for_values(Pokemon *mon, int origin) {
    NitroPortNewMon made = {
        .origin = origin,
        .species = (int)GetMonData(mon, MON_DATA_SPECIES, NULL),
        .level = (int)GetMonData(mon, MON_DATA_LEVEL, NULL),
        .trainer_id = GetMonData(mon, MON_DATA_OT_ID, NULL),
        .personality = GetMonData(mon, MON_DATA_PERSONALITY, NULL),
        .gender_ratio = species_value(mon, BASE_GENDER_RATIO),
    };
    const u32 old = made.personality;

    for (int i = 0; i < STATS; ++i) {
        made.iv[i] = (int)GetMonData(mon, MON_DATA_HP_IV + i, NULL);
    }
    if (!NitroPort_AskPokemonMade(&made)) {
        return;
    }
    for (int i = 0; i < STATS; ++i) {
        SetMonData(mon, MON_DATA_HP_IV + i, &made.iv[i]);
    }
    if (made.personality != old) {
        const int second = species_value(mon, BASE_ABILITY_2);
        const int ability = (made.personality & 1) != 0 && second != 0
                                ? second
                                : species_value(mon, BASE_ABILITY_1);
        NitroPort_ChangePersonality(mon, made.personality);
        SetMonData(mon, MON_DATA_ABILITY, &ability);
    }
    CalcMonLevelAndStats(mon);
}

static void ask_for_moves(Pokemon *mon, int origin, int trainer) {
    int moves[MAX_MON_MOVES];
    int item = (int)GetMonData(mon, MON_DATA_HELD_ITEM, NULL);

    for (int i = 0; i < MAX_MON_MOVES; ++i) {
        moves[i] = (int)GetMonData(mon, MON_DATA_MOVE1 + i, NULL);
    }
    if (!NitroPort_AskMoveset(origin, trainer, (int)GetMonData(mon, MON_DATA_SPECIES, NULL),
                              (int)GetMonData(mon, MON_DATA_LEVEL, NULL), moves, &item)) {
        return;
    }
    for (int i = 0; i < MAX_MON_MOVES; ++i) {
        MonSetMoveInSlot(mon, (u16)moves[i], (u8)i);
    }
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
}

void NitroPort_GameMonMade(void *mon, int origin, int trainer) {
    if (NitroPort_CheatListens(NITRO_PORT_EVENT_POKEMON_MADE)) {
        ask_for_values(mon, origin);
    }
    if (NitroPort_CheatListens(NITRO_PORT_EVENT_MOVESET)) {
        ask_for_moves(mon, origin, trainer);
    }
}

/* --------------------------------------------------------------- an item */

/* The scripts of items lying on the ground, and of hidden ones. */
enum {
    BALL_SCRIPTS = 7000,
    HIDDEN_SCRIPTS = 8000,
    ITEM_SCRIPTS_END = 8800,
};

/* What the story may need, which scripts can neither take away nor hand out. */
static BOOL is_story_item(int item) {
    return GetItemAttr((u16)item, ITEMATTR_FIELD_POCKET, HEAP_ID_FIELD1) == POCKET_KEY_ITEMS ||
           (item >= ITEM_HM01 && item <= ITEM_HM08);
}

void NitroPort_GameSwapItem(void *field_system, unsigned short *item, unsigned short *count) {
    FieldSystem *const field = field_system;
    u16 *const item_var = FieldSysGetAttrAddr(field, SCRIPTENV_SPECIAL_VAR_8004);
    u16 *const count_var = FieldSysGetAttrAddr(field, SCRIPTENV_SPECIAL_VAR_8005);
    const int script = *(u16 *)FieldSysGetAttrAddr(field, SCRIPTENV_ACTIVE_SCRIPT_NUMBER);
    int new_item = *item, new_count = *count;

    /* Only the shared "obtained an item" scripts keep both in these. */
    if (*item == 0 || *item_var != *item || *count_var != *count || is_story_item(*item)) {
        return;
    }
    if (script >= BALL_SCRIPTS && script < ITEM_SCRIPTS_END) {
        NitroPort_AskItemFound(script, script >= HIDDEN_SCRIPTS, &new_item, &new_count);
    } else {
        /* A script number only means something on its map. */
        NitroPort_AskItemGiven((int)field->location->mapId << 16 | script, &new_item, &new_count);
    }
    if (is_story_item(new_item)) {
        return;
    }
    *item = *item_var = (u16)new_item;
    *count = *count_var = (u16)new_count;
}

/* --------------------------------------------------------------- weather */

int NitroPort_GameWeather(int map, int weather) {
    static const u8 k_from_game[] = {
        [WEATHER_SUNNY] = NITRO_PORT_WEATHER_CLEAR,
        [WEATHER_RAIN] = NITRO_PORT_WEATHER_RAIN,
        [WEATHER_HEAVY_RAIN] = NITRO_PORT_WEATHER_RAIN,
        [WEATHER_THUNDERSTORM] = NITRO_PORT_WEATHER_RAIN,
        [WEATHER_UNKNOWN_4] = NITRO_PORT_WEATHER_RAIN,
        [WEATHER_SNOW] = NITRO_PORT_WEATHER_SNOW,
        [WEATHER_BLIZZARD] = NITRO_PORT_WEATHER_HAIL,
        [WEATHER_SANDSTORM] = NITRO_PORT_WEATHER_SANDSTORM,
        [WEATHER_DIAMOND_DUST] = NITRO_PORT_WEATHER_SNOW,
        [WEATHER_UNKNOWN_9] = NITRO_PORT_WEATHER_FOG,
        [WEATHER_UNKNOWN_10] = NITRO_PORT_WEATHER_FOG,
    };
    static const u8 k_to_game[] = {
        [NITRO_PORT_WEATHER_CLEAR] = WEATHER_SUNNY,
        [NITRO_PORT_WEATHER_RAIN] = WEATHER_RAIN,
        [NITRO_PORT_WEATHER_SNOW] = WEATHER_SNOW,
        [NITRO_PORT_WEATHER_HAIL] = WEATHER_BLIZZARD,
        [NITRO_PORT_WEATHER_SANDSTORM] = WEATHER_SANDSTORM,
        [NITRO_PORT_WEATHER_FOG] = WEATHER_UNKNOWN_9,
    };

    if (weather < 0 || weather >= (int)NELEMS(k_from_game)) {
        return weather; /* dark caves */
    }
    const int old = k_from_game[weather];
    const int new = NitroPort_AskWeather(map, old);
    return new == old ? weather : k_to_game[new];
}
