/*
 * kj_requests_hgss.c: what cheats and the port's menu have the field do in
 * HeartGold: using an item, saving, and naming areas and items. Saving keeps to
 * the places and the save file the game itself would allow.
 */

#include <nitro_port_cheats.h>
#include <nitro_port_menu.h>

#include "global.h"

#include "constants/global_fieldmap.h"
#include "constants/sndseq.h"
#include "msgdata/msg.naix"

#include "bag.h"
#include "field_system.h"
#include "field_terrain.h"
#include "field_use_item.h"
#include "item.h"
#include "map_section.h"
#include "msgdata.h"
#include "overlay_01.h"
#include "player_avatar.h"
#include "player_avatar_movement.h"
#include "pm_string.h"
#include "save.h"
#include "sound_playback.h"

#include "kj_field.h"

static int s_next_item;
static BOOL s_went_through_wall;

void NitroPort_UseItemNext(int item) {
    s_next_item = item;
}

void NitroPort_GameWentThroughWall(void) {
    s_went_through_wall = TRUE;
}

/* Inside something, or with no way to step off the tile. */
static BOOL is_stuck(FieldSystem *field) {
    PlayerAvatar *player = field->playerAvatar;

    if (!s_went_through_wall || PlayerAvatar_GetState(player) == PLAYER_STATE_SURFING) {
        return FALSE;
    }
    if (FieldSystem_CheckTileCollision(field, PlayerAvatar_GetXCoord(player),
                                       PlayerAvatar_GetZCoord(player))) {
        return TRUE;
    }
    for (int direction = DIR_NORTH; direction <= DIR_EAST; ++direction) {
        const u32 collision =
            PlayerAvatar_CheckCollision(player, PlayerAvatar_GetMapObject(player), direction);
        if (collision == 0 || (collision & (PLAYER_COLLISION_WARP | PLAYER_COLLISION_LEDGE))) {
            return FALSE;
        }
    }
    return TRUE;
}

int NitroPort_GameMaySave(void *field_system) {
    return !is_stuck(field_system);
}

static void save(FieldSystem *field) {
    /* The game never writes over another player's file without asking. */
    if (is_stuck(field) || !NitroPort_GameBoxesAllowed() ||
        Save_FileDoesNotBelongToPlayer(field->saveData)) {
        return;
    }
    if (Field_SaveGameNormal(field)) {
        PlaySE(SEQ_SE_DP_SAVE);
    }
}

int NitroPort_GameFieldRequests(void *field_system) {
    FieldSystem *field = field_system;
    const enum PlayerMoveState moving = PlayerAvatar_GetPlayerMoveState(field->playerAvatar);

    if (moving != PLAYER_MOVE_STATE_NONE && moving != PLAYER_MOVE_STATE_END) {
        return 0;
    }
    if (NitroPort_TakeSaveRequest()) {
        save(field);
    }
    int item = NitroPort_TakeItemRequest();
    if (item == 0) {
        item = s_next_item;
    }
    s_next_item = 0;
    if (item == 0 || !Bag_HasItem(Save_Bag_Get(field->saveData), (u16)item, 1, HEAP_ID_FIELD2)) {
        return 0;
    }
    return UseItemInField(field, (u16)item);
}

int NitroPort_GameUsableItem(int index) {
    const Bag *bag = Save_Bag_Get(SaveData_Get());

    for (int i = 0; i < NUM_BAG_KEY_ITEMS; ++i) {
        const u16 item = bag->keyItems[i].id;
        if (item != ITEM_NONE && GetItemAttr(item, ITEMATTR_SELECTABLE, HEAP_ID_FIELD1) &&
            index-- == 0) {
            return item;
        }
    }
    return 0;
}

void NitroPort_GameAreaName(int area, unsigned short *out, int size) {
    MsgData *names = NewMsgDataFromNarc(MSGDATA_LOAD_LAZY, NARC_msgdata_msg, NARC_msg_msg_0279_bin,
                                        HEAP_ID_FIELD1);

    out[0] = EOS;
    if (names == NULL) {
        return;
    }
    if (area > 0 && Mapsec_GetType(area) == MAPSECTYPE_NORMAL &&
        Mapsec_GetIndexInType(area) < (int)MsgDataGetCount(names)) {
        String *name = NewString_ReadMsgData(names, Mapsec_GetIndexInType(area));
        CopyStringToU16Array(name, out, (u32)size);
        String_Delete(name);
    }
    DestroyMsgData(names);
}
