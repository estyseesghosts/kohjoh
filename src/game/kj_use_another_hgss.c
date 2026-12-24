/*
 * kj_use_another_hgss.c: the question HeartGold's party screen asks after an
 * item worked and the player has more of it. It uses the screen's own message
 * box and Yes/No prompt.
 */

#include <nitro_port_cheats.h>

#include "global.h"

#include "constants/items.h"
#include "msgdata/msg/msg_0300.h"

#include "bag.h"
#include "item.h"
#include "party_context_menu.h"
#include "party_menu.h"
#include "pm_string.h"
#include "render_window.h"
#include "sprite_system.h"

static int choose_again(PartyMenu *menu) {
    ClearFrameAndWindow2(&menu->windows[PARTY_MENU_WINDOW_ID_34], TRUE);
    PartyMenu_PrintMessageOnWindow32(menu, msg_0300_00033, TRUE);
    thunk_Sprite_SetPaletteOverride(menu->sprites[PARTY_MENU_SPRITE_ID_CURSOR], 0);
    return PARTY_MENU_STATE_USE_ITEM_SELECT_MON;
}

static int leave(PartyMenu *menu) {
    menu->args->selectedAction = PARTY_MENU_ACTION_RETURN_0;
    return PARTY_MENU_STATE_BEGIN_EXIT;
}

int NitroPort_GameUseAnother(void *party_menu, int leave_state) {
    PartyMenu *menu = party_menu;
    const u16 item = menu->args->itemId;
    u16 letters[NITRO_PORT_TEXT_MAX];

    /* No Pokemon is chosen after "It won't have any effect" and Sacred Ash. */
    if (!NitroPort_Cheat(NITRO_PORT_CHEAT_USE_ANOTHER) || item == ITEM_NONE ||
        menu->partyMonIndex >= PARTY_SIZE ||
        Bag_GetQuantity(menu->args->bag, item, HEAP_ID_PARTY_MENU) == 0) {
        return leave_state;
    }
    GetItemNameIntoString(menu->unformattedStrBuf, item, HEAP_ID_PARTY_MENU);
    NitroPort_UseAnotherText(String_cstr(menu->unformattedStrBuf), letters);
    CopyU16ArrayToString(menu->formattedStrBuf, letters);
    PartyMenu_PrintMessageOnWindow34(menu, -1, TRUE);
    menu->yesCallback = choose_again;
    menu->noCallback = leave;
    menu->afterTextPrinterState = PARTY_MENU_STATE_YES_NO_INIT;
    return PARTY_MENU_STATE_WAIT_TEXT_PRINTER;
}
