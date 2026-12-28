/*
 * kj_repel_hgss.c: the question HeartGold asks when a Repel wears off and
 * the player has another. It uses the game's own message box and Yes/No menu.
 */

#include <nitro_port_cheats.h>

#include "global.h"

#include "constants/items.h"
#include "constants/sndseq.h"

#include "bag.h"
#include "bg_window.h"
#include "dialog_box.h"
#include "field_system.h"
#include "heap.h"
#include "item.h"
#include "list_menu_2d.h"
#include "map_object.h"
#include "options.h"
#include "player_data.h"
#include "pm_string.h"
#include "render_window.h"
#include "roamer.h"
#include "save.h"
#include "sound_playback.h"
#include "task.h"

#include "kj_field.h"

typedef enum {
    ASK_PAUSE,
    ASK_PRINT,
    ASK_OPEN_MENU,
    ASK_ANSWER,
} ask_state;

typedef struct {
    ask_state state;
    int item;
    Window window;
    String *text;
    u8 printer;
    struct ListMenu2D *menu;
    BOOL paused;
    BOOL window_open;
} repel_question;

#define MENU_FRAME_TILE (1024 - (18 + 12) - 9)
#define MENU_FRAME_PALETTE 11

/* Where the games' scripts put their Yes/No menu. */
static const WindowTemplate k_menu_window = {
    .bgId = GF_BG_LYR_MAIN_3,
    .left = 25,
    .top = 13,
    .width = 6,
    .height = 4,
    .palette = 13,
    .baseTile = 0x21F,
};

static void open_message(FieldSystem *field, repel_question *ask) {
    Options *options = Save_PlayerData_GetOptionsAddr(field->saveData);
    u16 letters[NITRO_PORT_TEXT_MAX];

    NitroPort_RepelPromptText(ask->item, letters);
    ask->text = String_New(NITRO_PORT_TEXT_MAX, HEAP_ID_FIELD1);
    CopyU16ArrayToString(ask->text, letters);
    DialogBox_AddWindowToLayer3(field->bgConfig, &ask->window, GF_BG_LYR_MAIN_3);
    ask->window_open = TRUE;
    DialogBox_LoadFrame(&ask->window, options);
    ask->printer = DialogBox_PrintMessage(&ask->window, ask->text, options, TRUE);
}

static void use_repel(SaveData *save, int item) {
    u8 *steps = RoamerSave_GetRepelAddr(Save_Roamers_Get(save));

    *steps = (u8)GetItemAttr((u16)item, ITEMATTR_HOLD_EFFECT_PARAM, HEAP_ID_FIELD1);
    NitroPort_NoteRepelUsed(item);
    Bag_UseUpItem(Save_Bag_Get(save), (u16)item, 1, FALSE, HEAP_ID_FIELD1);
    PlaySE(SEQ_SE_DP_CARD2);
}

/* Idempotent: safe on both normal completion and task-chain destruction.
 * The env itself is freed by destroy_env once, after this returns. */
static void release_repel(FieldSystem *field, repel_question *ask) {
    if (ask->menu != NULL) {
        Clear2dMenuWindowAndDelete(ask->menu, HEAP_ID_FIELD1);
        ask->menu = NULL;
    }
    if (ask->text != NULL) {
        String_Delete(ask->text);
        ask->text = NULL;
    }
    if (ask->window_open) {
        ClearFrameAndWindow2(&ask->window, FALSE);
        RemoveWindow(&ask->window);
        ask->window_open = FALSE;
    }
    if (ask->paused) {
        MapObjectManager_UnpauseAllMovement(field->mapObjectManager);
        ask->paused = FALSE;
    }
}

static void destroy_env(TaskManager *task, void *env) {
    release_repel(TaskManager_GetFieldSystem(task), env);
    Heap_Free(env);
}

static BOOL ask_task(TaskManager *task) {
    FieldSystem *field = TaskManager_GetFieldSystem(task);
    repel_question *ask = TaskManager_GetEnvironment(task);

    switch (ask->state) {
    case ASK_PAUSE:
        if (!NitroPort_PauseField(field)) {
            break;
        }
        ask->paused = TRUE;
        PlaySE(SEQ_SE_DP_SELECT);
        open_message(field, ask);
        ask->state = ASK_PRINT;
        break;
    case ASK_PRINT:
        if (DialogBox_IsPrintFinished(ask->printer)) {
            String_Delete(ask->text);
            ask->text = NULL;
            ask->state = ASK_OPEN_MENU;
        }
        break;
    case ASK_OPEN_MENU:
        LoadUserFrameGfx1(field->bgConfig, GF_BG_LYR_MAIN_3, MENU_FRAME_TILE, MENU_FRAME_PALETTE, 0,
                          HEAP_ID_FIELD1);
        ask->menu = Std_CreateYesNoMenu(field->bgConfig, &k_menu_window, MENU_FRAME_TILE,
                                        MENU_FRAME_PALETTE, HEAP_ID_FIELD1);
        ask->state = ASK_ANSWER;
        break;
    case ASK_ANSWER: {
        const int answer = Handle2dMenuInput_DeleteOnFinish(ask->menu, HEAP_ID_FIELD1);
        ask->menu = NULL;
        if (answer == LIST_NOTHING_CHOSEN) {
            break;
        }
        if (answer == 0) {
            use_repel(field->saveData, ask->item);
        }
        release_repel(field, ask);
        return TRUE; /* FieldSystem_RunTaskFrame calls destroy_env to free ask. */
    }
    }
    return FALSE;
}

void NitroPort_GameAskRepel(void *field_system, int item) {
    FieldSystem *field = field_system;
    repel_question *ask = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof(*ask));
    if (ask == NULL) {
        return;
    }
    MI_CpuClear8(ask, sizeof(*ask));
    ask->item = item;
    TaskManager *task = FieldSystem_CreateTask(field, ask_task, ask);
    if (task != NULL) {
        TaskManager_SetEnvDestroy(task, destroy_env);
    }
}
