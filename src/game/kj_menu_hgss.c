/*
 * kj_menu_hgss.c: the port's own menu in HeartGold and SoulSilver. The engine
 * decides what it says; this draws it in the game's window and letters, and
 * opens the game's own screens. nitro_port_menu.h explains the parts.
 */

#include <nitro_port.h>
#include <nitro_port_menu.h>

#include "global.h"

#include "constants/sndseq.h"

#include "bg_window.h"
#include "field_overworld_restore.h"
#include "field_overworld_transition.h"
#include "field_system.h"
#include "font.h"
#include "heap.h"
#include "launch_application.h"
#include "list_menu_cursor.h"
#include "map_object.h"
#include "move_relearner.h"
#include "overlay_14.h"
#include "player_avatar.h"
#include "player_data.h"
#include "pm_string.h"
#include "render_window.h"
#include "save.h"
#include "sound_playback.h"
#include "system.h"
#include "task.h"
#include "text.h"

#include "kj_field.h"

typedef enum {
    MENU_PAUSE,
    MENU_SHOWN,
    MENU_LEAVE,
    MENU_IN_SCREEN,
    MENU_RETURN,
    MENU_BACK,
} menu_state;

typedef struct {
    menu_state state;
    int action; /* the NITRO_PORT_MENU_ screen that is open */
    Window window;
    void *screen;   /* what the open screen was given */
    u16 *moves;     /* the list the move relearner reads */
    u16 name_state; /* the naming screen's answer; the name is already set */
    BOOL paused;
    BOOL window_open;
} field_menu;

/* Free on the text layer while no message is up. */
enum {
    FRAME_TILE = 1024 - (18 + 12) - 9,
    FRAME_PALETTE = 11,
    TEXT_PALETTE = 13,
    WINDOW_TILE = 0x237,
    WINDOW_LEFT = 4,
    WINDOW_TOP = 4,
    WINDOW_WIDTH = 24,
    WINDOW_HEIGHT = 2 * (1 + NITRO_PORT_MENU_ROWS),
};

enum { LINE_PIXELS = 16, TEXT_LEFT = 12, TEXT_RIGHT = WINDOW_WIDTH * 8 - 4 };

#define TITLE_COLOR MAKE_TEXT_COLOR(3, 4, 15)
#define ROW_COLOR MAKE_TEXT_COLOR(1, 2, 15)

/* -------------------------------------------------------------- the window */

static void print(Window *window, const unsigned short *letters, BOOL to_the_right, u32 y,
                  u32 color) {
    String *text = String_New(NITRO_PORT_MENU_TEXT, HEAP_ID_FIELD1);
    CopyU16ArrayToString(text, letters);
    const u32 x = to_the_right ? TEXT_RIGHT - FontID_String_GetWidth(0, text, 0) : TEXT_LEFT;
    AddTextPrinterParameterizedWithColor(window, 0, text, x, y, TEXT_SPEED_NOTRANSFER, color, NULL);
    String_Delete(text);
}

static void draw(field_menu *menu) {
    struct ListMenuCursor *cursor = ListMenuCursorNew(HEAP_ID_FIELD1);
    unsigned short title[NITRO_PORT_MENU_TEXT];
    NitroPortMenuRow row;

    FillWindowPixelBuffer(&menu->window, 15);
    NitroPort_MenuTitle(title);
    print(&menu->window, title, FALSE, 0, TITLE_COLOR);
    for (int i = 0; i < NITRO_PORT_MENU_ROWS && NitroPort_MenuRow(i, &row); ++i) {
        const u32 y = (u32)(i + 1) * LINE_PIXELS;
        print(&menu->window, row.left, FALSE, y, ROW_COLOR);
        print(&menu->window, row.right, TRUE, y, ROW_COLOR);
        if (row.selected) {
            ListMenuUpdateCursorObj(cursor, &menu->window, 0, (u8)y);
        }
    }
    CopyWindowToVram(&menu->window);
    DestroyListMenuCursorObj(cursor);
}

static void show(FieldSystem *field, field_menu *menu) {
    LoadUserFrameGfx1(field->bgConfig, GF_BG_LYR_MAIN_3, FRAME_TILE, FRAME_PALETTE, 0,
                      HEAP_ID_FIELD1);
    LoadFontPal0(GF_PAL_LOCATION_MAIN_BG, TEXT_PALETTE * 0x20, HEAP_ID_FIELD1);
    AddWindowParameterized(field->bgConfig, &menu->window, GF_BG_LYR_MAIN_3, WINDOW_LEFT,
                           WINDOW_TOP, WINDOW_WIDTH, WINDOW_HEIGHT, TEXT_PALETTE, WINDOW_TILE);
    DrawFrameAndWindow1(&menu->window, TRUE, FRAME_TILE, FRAME_PALETTE);
    menu->window_open = TRUE;
    draw(menu);
    menu->state = MENU_SHOWN;
}

static void hide(field_menu *menu) {
    if (menu->window_open) {
        EraseFrameAndWindow1(&menu->window, FALSE);
        RemoveWindow(&menu->window);
        menu->window_open = FALSE;
    }
}

/* ------------------------------------------------------- the game's screens */

static Pokemon *chosen_mon(FieldSystem *field) {
    return Party_GetMonByIndex(SaveArray_Party_Get(field->saveData), NitroPort_MenuSlot());
}

static void open_naming(TaskManager *task, field_menu *menu) {
    FieldSystem *field = TaskManager_GetFieldSystem(task);
    Pokemon *mon = chosen_mon(field);
    u16 name[20];

    GetMonData(mon, MON_DATA_NICKNAME, name);
    CallTask_NamingScreen(task, NAME_SCREEN_POKEMON, (int)GetMonData(mon, MON_DATA_SPECIES, NULL),
                          POKEMON_NAME_LENGTH, NitroPort_MenuSlot(), name, &menu->name_state);
}

static MoveRelearnerArgs *open_relearner(FieldSystem *field, field_menu *menu) {
    MoveRelearnerArgs *args = MoveRelearner_New(HEAP_ID_FIELD2);

    menu->moves = MoveRelearner_GetEligibleLevelUpMoves(chosen_mon(field), HEAP_ID_FIELD2);
    args->mon = chosen_mon(field);
    args->profile = Save_PlayerData_GetProfile(field->saveData);
    args->options = Save_PlayerData_GetOptionsAddr(field->saveData);
    args->eligibleMoves = menu->moves;
    args->type = MOVE_RELEARNER_RELEARN;
    MoveRelearner_LaunchApp(field, args);
    return args;
}

static PCBoxArgs *open_boxes(FieldSystem *field) {
    PCBoxArgs *args = Heap_Alloc(HEAP_ID_FIELD2, sizeof(*args));

    args->saveData = field->saveData;
    args->menuInputStatePtr = &field->menuInputState;
    args->mode = 2; /* move Pokemon, which can do what the other modes do */
    PCBox_LaunchApp(field, args);
    return args;
}

static void open_screen(FieldSystem *field, field_menu *menu) {
    switch (menu->action) {
    case NITRO_PORT_MENU_RELEARN:
        menu->screen = open_relearner(field, menu);
        break;
    case NITRO_PORT_MENU_FORGET:
        menu->screen =
            LearnForgetMove_LaunchApp(HEAP_ID_FIELD2, field, (u8)NitroPort_MenuSlot(), 0);
        break;
    default:
        menu->screen = open_boxes(field);
        break;
    }
}

/* Frees whatever the open game screen owns. `move` receives the forgotten
 * move slot on normal completion, or NULL on task-chain destruction. */
static void free_screen(field_menu *menu, int *move) {
    if (move != NULL) {
        *move = -1;
    }
    switch (menu->action) {
    case NITRO_PORT_MENU_RENAME:
        break;
    case NITRO_PORT_MENU_RELEARN:
        if (menu->screen != NULL) {
            MoveRelearner_Delete(menu->screen);
            menu->screen = NULL;
        }
        Heap_Free(menu->moves);
        menu->moves = NULL;
        break;
    case NITRO_PORT_MENU_FORGET:
        if (move != NULL && menu->screen != NULL) {
            const int slot = MoveSelectionResult_GetMoveSlot(menu->screen);
            *move = slot < MAX_MON_MOVES ? slot : -1;
        }
        if (menu->screen != NULL) {
            Heap_Free(menu->screen);
            menu->screen = NULL;
        }
        break;
    default:
        if (menu->screen != NULL) {
            Heap_Free(menu->screen);
            menu->screen = NULL;
        }
        break;
    }
}

/* Tells the engine what came of the screen, and frees what it was given. */
static void finish_screen(field_menu *menu) {
    int move = -1;

    free_screen(menu, &move);
    NitroPort_MenuReturned(move);
}

/* Idempotent: safe on both normal completion and task-chain destruction.
 * The env itself is freed by destroy_env once, after this returns. */
static void release_menu(FieldSystem *field, field_menu *menu) {
    hide(menu);
    free_screen(menu, NULL);
    if (menu->paused) {
        MapObjectManager_UnpauseAllMovement(field->mapObjectManager);
        menu->paused = FALSE;
    }
}

static void destroy_env(TaskManager *task, void *env) {
    release_menu(TaskManager_GetFieldSystem(task), env);
    Heap_Free(env);
}

/* ---------------------------------------------------------------- the task */

static int pressed_answer(void) {
    static const struct {
        int button, key;
    } k_keys[] = {
        {PAD_BUTTON_A, NITRO_PORT_MENU_KEY_A},    {PAD_BUTTON_B, NITRO_PORT_MENU_KEY_B},
        {PAD_KEY_UP, NITRO_PORT_MENU_KEY_UP},     {PAD_KEY_DOWN, NITRO_PORT_MENU_KEY_DOWN},
        {PAD_KEY_LEFT, NITRO_PORT_MENU_KEY_LEFT}, {PAD_KEY_RIGHT, NITRO_PORT_MENU_KEY_RIGHT},
    };

    if (gSystem.newKeys & PAD_BUTTON_SELECT) {
        return NITRO_PORT_MENU_CLOSE;
    }
    for (int i = 0; i < (int)NELEMS(k_keys); ++i) {
        const int keys =
            k_keys[i].button & PAD_PLUS_KEY_MASK ? gSystem.newAndRepeatedKeys : gSystem.newKeys;
        if (keys & k_keys[i].button) {
            return NitroPort_MenuPress(k_keys[i].key);
        }
    }
    return NITRO_PORT_MENU_STAY;
}

static BOOL menu_task(TaskManager *task) {
    FieldSystem *field = TaskManager_GetFieldSystem(task);
    field_menu *menu = TaskManager_GetEnvironment(task);

    switch (menu->state) {
    case MENU_PAUSE:
        if (NitroPort_PauseField(field)) {
            menu->paused = TRUE;
            PlaySE(SEQ_SE_DP_WIN_OPEN);
            show(field, menu);
        }
        break;
    case MENU_SHOWN: {
        const int answer = pressed_answer();
        if (answer == NITRO_PORT_MENU_STAY) {
            break;
        }
        PlaySE(SEQ_SE_DP_SELECT);
        if (answer == NITRO_PORT_MENU_REDRAW) {
            draw(menu);
            break;
        }
        hide(menu);
        if (answer == NITRO_PORT_MENU_CLOSE || answer == NITRO_PORT_MENU_USE_ITEM ||
            answer == NITRO_PORT_MENU_QUIT) {
            const int item = answer == NITRO_PORT_MENU_USE_ITEM ? NitroPort_MenuItem() : 0;
            NitroPort_MenuClose();
            release_menu(field, menu);
            NitroPort_UseItemNext(item);
            if (answer == NITRO_PORT_MENU_QUIT) {
                NitroPort_Terminate();
            }
            return TRUE; /* FieldSystem_RunTaskFrame calls destroy_env to free menu. */
        }
        menu->action = answer;
        if (answer == NITRO_PORT_MENU_RENAME) {
            PaletteFadeUntilFinished(task);
        } else {
            CallTask_FadeOutAndLeaveOverworld(task);
        }
        menu->state = MENU_LEAVE;
        break;
    }
    case MENU_LEAVE:
        if (menu->action == NITRO_PORT_MENU_RENAME) {
            open_naming(task, menu); /* leaves the map and comes back by itself */
            menu->state = MENU_RETURN;
        } else {
            open_screen(field, menu);
            menu->state = MENU_IN_SCREEN;
        }
        break;
    case MENU_IN_SCREEN:
        if (!FieldSystem_ApplicationIsRunning(field)) {
            CallTask_RestoreOverworld(task);
            menu->state = MENU_RETURN;
        }
        break;
    case MENU_RETURN:
        MapObjectManager_PauseAllMovement(field->mapObjectManager);
        finish_screen(menu);
        CallTask_FadeFromBlack(task);
        menu->state = MENU_BACK;
        break;
    case MENU_BACK:
        show(field, menu);
        break;
    }
    return FALSE;
}

int NitroPort_GameOpenMenu(void *field_system) {
    FieldSystem *field = field_system;
    const enum PlayerMoveState moving = PlayerAvatar_GetPlayerMoveState(field->playerAvatar);

    if ((moving != PLAYER_MOVE_STATE_NONE && moving != PLAYER_MOVE_STATE_END) ||
        !NitroPort_MenuOpen()) {
        return FALSE;
    }
    field_menu *menu = Heap_AllocAtEnd(HEAP_ID_FIELD2, sizeof(*menu));
    if (menu == NULL) {
        return FALSE;
    }
    MI_CpuClear8(menu, sizeof(*menu));
    TaskManager *task = FieldSystem_CreateTask(field, menu_task, menu);
    if (task != NULL) {
        TaskManager_SetEnvDestroy(task, destroy_env);
    }
    return TRUE;
}
