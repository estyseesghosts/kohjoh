/*
 * kj_mon_hgss.c: the Pokemon tools of the port's menu in HeartGold and
 * SoulSilver. The engine's nitro_port_menu.h says what each function promises.
 */

#include <nitro_port_menu.h>

#include "global.h"

#include "constants/pokemon.h"

#include "heap.h"
#include "launch_application.h"
#include "move_relearner.h"
#include "msgdata.h"
#include "party.h"
#include "pm_string.h"
#include "pokemon.h"
#include "save.h"

#define NICKNAME_LETTERS (POKEMON_NAME_LENGTH + 1)

static Pokemon *party_mon(int slot) {
    return Party_GetMonByIndex(SaveArray_Party_Get(SaveData_Get()), slot);
}

static void copy_letters(const u16 *from, unsigned short *out, int size) {
    int n = 0;
    while (n < size - 1 && from[n] != EOS) {
        out[n] = from[n];
        ++n;
    }
    out[n] = EOS;
}

void NitroPort_GameMonName(int slot, unsigned short *out, int size) {
    u16 name[NICKNAME_LETTERS + 1];
    GetMonData(party_mon(slot), MON_DATA_NICKNAME, name);
    copy_letters(name, out, size);
}

static BOOL can_relearn(Pokemon *mon) {
    u16 *moves = MoveRelearner_GetEligibleLevelUpMoves(mon, HEAP_ID_FIELD1);
    const BOOL any = MoveRelearner_IsValidMove(moves);
    Heap_Free(moves);
    return any;
}

static int species_value(Pokemon *mon, int value) {
    return GetMonBaseStat_HandleAlternateForm((int)GetMonData(mon, MON_DATA_SPECIES, NULL),
                                              (int)GetMonData(mon, MON_DATA_FORM, NULL), value);
}

int NitroPort_GameMonDetails(int slot, NitroPortMonDetails *out) {
    Pokemon *mon = party_mon(slot);

    if (!GetMonData(mon, MON_DATA_SPECIES_EXISTS, NULL) ||
        GetMonData(mon, MON_DATA_CHECKSUM_FAILED, NULL) || GetMonData(mon, MON_DATA_IS_EGG, NULL)) {
        return FALSE;
    }
    for (int i = 0; i < 6; ++i) {
        out->iv[i] = (int)GetMonData(mon, MON_DATA_HP_IV + i, NULL);
        out->ev[i] = (int)GetMonData(mon, MON_DATA_HP_EV + i, NULL);
    }
    out->nature = GetMonNature(mon);
    out->ability = (int)GetMonData(mon, MON_DATA_ABILITY, NULL);
    out->abilities[0] = species_value(mon, BASE_ABILITY_1);
    out->abilities[1] = species_value(mon, BASE_ABILITY_2);
    out->can_relearn = can_relearn(mon);
    out->can_forget = GetMonData(mon, MON_DATA_MOVE1 + 1, NULL) != 0;
    return TRUE;
}

void NitroPort_GameSetMonNature(int slot, int nature, int which) {
    Pokemon *mon = party_mon(slot);
    const int second = species_value(mon, BASE_ABILITY_2);
    u8 ability = (u8)GetMonData(mon, MON_DATA_ABILITY, NULL);
    const u32 old = GetMonData(mon, MON_DATA_PERSONALITY, NULL);

    if (second != 0) {
        ability = (u8)(which != 0 ? second : species_value(mon, BASE_ABILITY_1));
    } else {
        which = (int)(old & 1);
    }
    const u32 trainer = GetMonData(mon, MON_DATA_OT_ID, NULL);
    NitroPort_ChangePersonality(
        mon, NitroPort_FindPersonality(trainer, old, NitroPort_IsShiny(trainer, old),
                                       species_value(mon, BASE_GENDER_RATIO), nature, which));
    SetMonData(mon, MON_DATA_ABILITY, &ability);
    CalcMonLevelAndStats(mon);
}

void NitroPort_GameMonMoveName(int slot, int move, unsigned short *out, int size) {
    String *name =
        GetMoveName(GetMonData(party_mon(slot), MON_DATA_MOVE1 + move, NULL), HEAP_ID_FIELD1);
    copy_letters(String_cstr(name), out, size);
    String_Delete(name);
}

void NitroPort_GameForgetMove(int slot, int move) {
    MonDeleteMoveSlot(party_mon(slot), (u32)move);
}
