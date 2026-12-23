/*
 * kj_cheats_hgss.c: what cheat scripts can look up and do in HeartGold and
 * SoulSilver. The engine's nitro_port_cheats.h says what each function promises.
 */

#include <nitro_port_cheats.h>

#include "global.h"

#include "constants/items.h"
#include "constants/maps.h"
#include "constants/pokemon.h"

#include "bag.h"
#include "item.h"
#include "party.h"
#include "player_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "save_arrays.h"
#include "save_local_field_data.h"
#include "save_vars_flags.h"
#include "sys_flags.h"

static Party *player_party(void) {
    return SaveArray_Party_Get(SaveData_Get());
}

int NitroPort_GamePartyCount(void) {
    return Party_GetCount(player_party());
}

int NitroPort_GamePartyMon(int slot, NitroPortCheatMon *out) {
    Pokemon *mon = Party_GetMonByIndex(player_party(), slot);
    if (!GetMonData(mon, MON_DATA_SPECIES_EXISTS, NULL) ||
        GetMonData(mon, MON_DATA_CHECKSUM_FAILED, NULL)) {
        return FALSE;
    }
    out->personality = GetMonData(mon, MON_DATA_PERSONALITY, NULL);
    out->species = (int)GetMonData(mon, MON_DATA_SPECIES, NULL);
    out->level = (int)GetMonData(mon, MON_DATA_LEVEL, NULL);
    out->hp = (int)GetMonData(mon, MON_DATA_HP, NULL);
    out->max_hp = (int)GetMonData(mon, MON_DATA_MAX_HP, NULL);
    out->item = (int)GetMonData(mon, MON_DATA_HELD_ITEM, NULL);
    out->shiny = MonIsShiny(mon);
    out->egg = GetMonData(mon, MON_DATA_IS_EGG, NULL) != 0;
    return TRUE;
}

/* Another Pokemon that could fight, apart from the one in `slot`. */
static BOOL has_another_fighter(Party *party, int slot) {
    for (int i = 0; i < Party_GetCount(party); ++i) {
        Pokemon *mon = Party_GetMonByIndex(party, i);
        if (i != slot && GetMonData(mon, MON_DATA_HP, NULL) != 0 &&
            !GetMonData(mon, MON_DATA_IS_EGG, NULL) &&
            !GetMonData(mon, MON_DATA_CHECKSUM_FAILED, NULL)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Places that have put the party aside, or chosen from it by position. */
static BOOL party_is_in_use(SaveData *save) {
    SaveVarsFlags *flags = Save_VarsFlags_Get(save);
    const int map = LocalFieldData_GetCurrentPosition(Save_LocalFieldData_Get(save))->mapId;
    return Save_VarsFlags_CheckSafariSysFlag(flags) || Save_VarsFlags_CheckBugContestFlag(flags) ||
           Save_VarsFlags_CheckPalParkSysFlag(flags) ||
           (map >= MAP_BATTLE_PARK_UNUSED_1 && map <= MAP_BATTLE_FRONTIER_BATTLE_ARCADE);
}

int NitroPort_GameBoxMon(int slot) {
    SaveData *save = SaveData_Get();
    Party *party = player_party();
    Pokemon *mon = Party_GetMonByIndex(party, slot);

    if (!NitroPort_CheatInWarp() || party_is_in_use(save) || !has_another_fighter(party, slot) ||
        ItemIdIsMail((u16)GetMonData(mon, MON_DATA_HELD_ITEM, NULL))) {
        return FALSE;
    }
    Mon_UpdateShayminForm(mon, SHAYMIN_LAND);
    if (!PCStorage_PlaceMonInFirstEmptySlotInAnyBox(SaveArray_PCStorage_Get(save),
                                                    Mon_GetBoxMon(mon))) {
        return FALSE;
    }
    return Party_RemoveMon(party, slot);
}

int NitroPort_GameItemCount(int item) {
    if (item > ITEM_ENIGMA_STONE) {
        return 0;
    }
    return Bag_GetQuantity(Save_Bag_Get(SaveData_Get()), (u16)item, HEAP_ID_3);
}

int NitroPort_GameHasBall(void) {
    return Bag_PocketNotEmpty(Save_Bag_Get(SaveData_Get()), POCKET_BALLS);
}

int NitroPort_GameBadges(void) {
    return PlayerProfile_CountBadges(Save_PlayerData_GetProfile(SaveData_Get()));
}

int NitroPort_GameFirstStage(int species) {
    const int first = ReadFromPersonalPmsNarc((u16)species);
    return first != 0 ? first : species;
}
