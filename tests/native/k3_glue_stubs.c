/* Host stand-ins for the pokeheartgold functions used by kohjoh's field glue.
 * All state is explicit and resettable; allocation counters let the harness
 * prove that every resource has exactly one teardown path. */
#include "game_api.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "constants/pokemon.h"

#include <nitro_port_cheats.h>
#include <nitro_port_menu.h>

#define BOXES 24
#define MONS_PER_BOX 30

static SaveData s_save;
static SaveVarsFlags s_flags;
static LocalFieldData s_local;
static RoamerSaveData s_roamers;
static Options s_options;
static PlayerProfile s_profile;
static Bag s_bag;
static FieldSystem s_field;
static MapObjectManager s_map_objects;
static PlayerAvatar s_avatar;
static BgConfig s_bg;
SystemData gSystem;
static TaskManager *s_task_chain;

/* Harness controls. */
int k3_oom;
int k3_boxes_free;
int k3_in_warp;
int k3_print_finished;
int k3_menu_answer;
int k3_pause_field;
int k3_live_allocs;
int k3_live_strings;
int k3_live_menus;
int k3_live_windows;
int k3_map_objects_paused;
int k3_task_created;
int k3_menu_open;
int k3_repel_used_item;
int k3_menu_closed;
int k3_terminated;
int k3_pause_calls;
int k3_destroy_calls;
int k3_live_screens;
int k3_menu_action;
int k3_app_running;

const SaveData *k3_save(void) {
    return &s_save;
}
TaskManager *k3_task(void) {
    return s_task_chain;
}
FieldSystem *k3_field(void) {
    return &s_field;
}
int k3_party_form(int slot) {
    return s_save.party.mons[slot].box.form;
}
int k3_party_species(int slot) {
    return s_save.party.mons[slot].box.species;
}
int k3_party_count(void) {
    return s_save.party.count;
}
int k3_box_form(int index) {
    return s_save.storage.mons[index].form;
}

void k3_reset(void) {
    memset(&s_save, 0, sizeof(s_save));
    memset(&s_flags, 0, sizeof(s_flags));
    memset(&s_local, 0, sizeof(s_local));
    memset(&s_roamers, 0, sizeof(s_roamers));
    memset(&s_field, 0, sizeof(s_field));
    memset(&s_map_objects, 0, sizeof(s_map_objects));
    memset(&s_avatar, 0, sizeof(s_avatar));
    memset(&s_bg, 0, sizeof(s_bg));
    memset(&gSystem, 0, sizeof(gSystem));
    s_save.options = &s_options;
    s_save.profile = &s_profile;
    s_save.flags = &s_flags;
    s_save.local = &s_local;
    s_save.roamers = &s_roamers;
    s_save.bag = &s_bag;
    s_flags.safari = s_flags.bug_contest = s_flags.pal_park = FALSE;
    s_local.position.mapId = 0;
    s_field.saveData = &s_save;
    s_field.bgConfig = &s_bg;
    s_field.mapObjectManager = &s_map_objects;
    s_field.playerAvatar = &s_avatar;
    s_task_chain = NULL;
    k3_oom = k3_boxes_free = k3_in_warp = k3_print_finished = 0;
    k3_menu_answer = LIST_NOTHING_CHOSEN;
    k3_pause_field = TRUE;
    k3_live_allocs = k3_live_strings = k3_live_menus = k3_live_windows = 0;
    k3_map_objects_paused = k3_task_created = k3_menu_open = 0;
    k3_repel_used_item = k3_menu_closed = k3_terminated = k3_pause_calls = k3_destroy_calls = 0;
    k3_live_screens = 0;
    k3_menu_action = 0;
    k3_app_running = 1;
    /* A default party: Sky Forme Shaymin plus a healthy second fighter. */
    s_save.party.count = 2;
    s_save.party.mons[0].exists = TRUE;
    s_save.party.mons[0].box.species = 492; /* SPECIES_SHAYMIN */
    s_save.party.mons[0].box.form = 1;      /* SHAYMIN_SKY */
    s_save.party.mons[0].level = 50;
    s_save.party.mons[0].hp = 100;
    s_save.party.mons[0].max_hp = 100;
    s_save.party.mons[1].exists = TRUE;
    s_save.party.mons[1].box.species = 25; /* Pikachu */
    s_save.party.mons[1].hp = 50;
    s_save.party.mons[1].max_hp = 50;
}

void k3_fill_boxes(int free_slots) {
    k3_boxes_free = free_slots;
    for (int i = 0; i < BOXES * MONS_PER_BOX; ++i) {
        s_save.storage.mons[i].species = free_slots > 0 ? 0 : 25;
    }
    int slots = BOXES * MONS_PER_BOX - free_slots;
    for (int i = 0; i < slots; ++i) {
        s_save.storage.mons[i].species = 25;
    }
}

SaveData *SaveData_Get(void) {
    return &s_save;
}
Party *SaveArray_Party_Get(SaveData *save) {
    return &save->party;
}
PCStorage *SaveArray_PCStorage_Get(SaveData *save) {
    return &save->storage;
}
Bag *Save_Bag_Get(SaveData *save) {
    return save->bag;
}
PlayerProfile *Save_PlayerData_GetProfile(SaveData *save) {
    return save->profile;
}
Options *Save_PlayerData_GetOptionsAddr(SaveData *save) {
    return save->options;
}
SaveVarsFlags *Save_VarsFlags_Get(SaveData *save) {
    return save->flags;
}
LocalFieldData *Save_LocalFieldData_Get(SaveData *save) {
    return save->local;
}
RoamerSaveData *Save_Roamers_Get(SaveData *save) {
    return save->roamers;
}
FieldPosition *LocalFieldData_GetCurrentPosition(LocalFieldData *data) {
    return &data->position;
}
BOOL Save_VarsFlags_CheckSafariSysFlag(SaveVarsFlags *flags) {
    return flags->safari;
}
BOOL Save_VarsFlags_CheckBugContestFlag(SaveVarsFlags *flags) {
    return flags->bug_contest;
}
BOOL Save_VarsFlags_CheckPalParkSysFlag(SaveVarsFlags *flags) {
    return flags->pal_park;
}
u8 *RoamerSave_GetRepelAddr(RoamerSaveData *roamer) {
    return &roamer->repel_steps;
}

int Party_GetCount(const Party *party) {
    return party->count;
}
Pokemon *Party_GetMonByIndex(Party *party, int slot) {
    assert(slot >= 0 && slot < 6);
    return &party->mons[slot];
}
BOOL Party_RemoveMon(Party *party, int slot) {
    assert(slot >= 0 && slot < party->count);
    for (int i = slot; i + 1 < party->count; ++i) {
        party->mons[i] = party->mons[i + 1];
    }
    --party->count;
    return TRUE;
}
u32 GetMonData(Pokemon *mon, int attr, void *ptr) {
    (void)ptr;
    switch (attr) {
    case MON_DATA_SPECIES_EXISTS:
        return (u32)mon->exists;
    case MON_DATA_CHECKSUM_FAILED:
        return (u32)mon->checksum_failed;
    case MON_DATA_PERSONALITY:
        return mon->box.personality;
    case MON_DATA_SPECIES:
        return (u32)mon->box.species;
    case MON_DATA_HELD_ITEM:
        return mon->box.held_item;
    case MON_DATA_IS_EGG:
        return (u32)mon->egg;
    case MON_DATA_LEVEL:
        return (u32)mon->level;
    case MON_DATA_HP:
        return (u32)mon->hp;
    case MON_DATA_MAX_HP:
        return (u32)mon->max_hp;
    default:
        return 0;
    }
}
u8 MonIsShiny(Pokemon *mon) {
    return (u8)mon->shiny;
}
BoxPokemon *Mon_GetBoxMon(Pokemon *mon) {
    return &mon->box;
}
void CopyPokemonToBoxPokemon(const Pokemon *src, BoxPokemon *dest) {
    *dest = src->box;
}
void CopyPokemonToPokemon(const Pokemon *src, Pokemon *dest) {
    *dest = *src;
}
void BoxMon_UpdateShayminForm(BoxPokemon *boxMon, int form) {
    if (boxMon->species == 492) {
        boxMon->form = form;
    }
}
void Mon_UpdateShayminForm(Pokemon *mon, int form) {
    BoxMon_UpdateShayminForm(&mon->box, form);
}
BOOL PCStorage_PlaceMonInFirstEmptySlotInAnyBox(PCStorage *storage, BoxPokemon *boxMon) {
    if (k3_boxes_free <= 0) {
        return FALSE;
    }
    for (int i = 0; i < BOXES * MONS_PER_BOX; ++i) {
        if (storage->mons[i].species == 0) {
            storage->mons[i] = *boxMon;
            --k3_boxes_free;
            return TRUE;
        }
    }
    return FALSE;
}
BOOL ItemIdIsMail(u16 itemId) {
    return itemId >= 100 && itemId <= 101;
}
s32 GetItemAttr(u16 itemId, u16 attrno, int heapID) {
    (void)itemId;
    (void)attrno;
    (void)heapID;
    return 10;
}
BOOL Bag_PocketNotEmpty(Bag *bag, int pocket) {
    (void)bag;
    (void)pocket;
    return TRUE;
}
int Bag_GetQuantity(Bag *bag, u16 itemId, int heapID) {
    (void)bag;
    (void)itemId;
    (void)heapID;
    return 3;
}
BOOL Bag_AddItem(Bag *bag, u16 itemId, u16 quantity, int heapID) {
    (void)bag;
    (void)itemId;
    (void)quantity;
    (void)heapID;
    return TRUE;
}
BOOL Bag_UseUpItem(Bag *bag, u16 itemId, u16 quantity, BOOL teaching, int heapID) {
    (void)bag;
    (void)quantity;
    (void)teaching;
    (void)heapID;
    ++k3_repel_used_item;
    (void)itemId;
    return TRUE;
}
u32 PlayerProfile_CountBadges(PlayerProfile *profile) {
    (void)profile;
    return 0;
}
u32 PlayerProfile_GetMoney(PlayerProfile *profile) {
    (void)profile;
    return 100;
}
void PlayerProfile_AddMoney(PlayerProfile *profile, u32 amount) {
    (void)profile;
    (void)amount;
}
void HealParty(Party *party) {
    (void)party;
}
u16 ReadFromPersonalPmsNarc(u16 species) {
    return species > 493 ? 0 : species;
}

/* ---- heap / task ---- */
void *Heap_Alloc(int heapID, u32 size) {
    (void)heapID;
    if (k3_oom) {
        return NULL;
    }
    ++k3_live_allocs;
    return calloc(1, size);
}
void *Heap_AllocAtEnd(int heapID, u32 size) {
    return Heap_Alloc(heapID, size);
}
void Heap_Free(void *ptr) {
    if (ptr != NULL) {
        --k3_live_allocs;
        free(ptr);
    }
}
void Heap_FreeExplicit(int heapID, void *ptr) {
    (void)heapID;
    Heap_Free(ptr);
}
void MI_CpuClear8(void *dest, u32 size) {
    memset(dest, 0, size);
}

TaskManager *FieldSystem_CreateTask(FieldSystem *field, TaskFunc func, void *env) {
    TaskManager *task;
    if (k3_oom) {
        return NULL;
    }
    task = calloc(1, sizeof(*task));
    task->func = func;
    task->env = env;
    task->fieldSystem = field;
    task->prev = s_task_chain;
    s_task_chain = task;
    ++k3_task_created;
    return task;
}
FieldSystem *TaskManager_GetFieldSystem(TaskManager *taskman) {
    return taskman->fieldSystem;
}
void *TaskManager_GetEnvironment(TaskManager *taskman) {
    return taskman->env;
}
void TaskManager_SetEnvDestroy(TaskManager *taskman,
                               void (*destroy)(TaskManager *taskman, void *env)) {
#ifdef SDK_PORT_3DS
    taskman->envDestroy = destroy;
#else
    (void)taskman;
    (void)destroy;
#endif
}
void TaskManager_Jump(TaskManager *taskman, TaskFunc func, void *env) {
#ifdef SDK_PORT_3DS
    if (taskman->envDestroy != NULL) {
        taskman->envDestroy(taskman, taskman->env);
        taskman->envDestroy = NULL;
    }
#endif
    taskman->func = func;
    taskman->env = env;
}
/* Models FieldSystem_RunTaskFrame and FieldSystem_Delete's chain teardown. */
BOOL k3_run_task_frame(void) {
    TaskManager *task = s_task_chain;
    if (task == NULL) {
        return FALSE;
    }
    if (task->func(task) == TRUE) {
        TaskManager *prev = task->prev;
#ifdef SDK_PORT_3DS
        if (task->envDestroy != NULL) {
            task->envDestroy(task, task->env);
            ++k3_destroy_calls;
        }
#endif
        free(task);
        s_task_chain = prev;
        return TRUE;
    }
    return FALSE;
}
void k3_destroy_task_chain(void) {
    while (s_task_chain != NULL) {
        TaskManager *task = s_task_chain;
        s_task_chain = task->prev;
#ifdef SDK_PORT_3DS
        if (task->envDestroy != NULL) {
            task->envDestroy(task, task->env);
            ++k3_destroy_calls;
        }
#endif
        free(task);
    }
}
BOOL FieldSystem_ApplicationIsRunning(FieldSystem *field) {
    (void)field;
    return k3_app_running != 0;
}
enum PlayerMoveState PlayerAvatar_GetPlayerMoveState(PlayerAvatar *avatar) {
    (void)avatar;
    return PLAYER_MOVE_STATE_NONE;
}
void MapObjectManager_PauseAllMovement(MapObjectManager *manager) {
    (void)manager;
    k3_map_objects_paused = 1;
}
void MapObjectManager_UnpauseAllMovement(MapObjectManager *manager) {
    (void)manager;
    k3_map_objects_paused = 0;
}

/* ---- windows, strings, menus ---- */
void NitroPort_RepelPromptText(int item, u16 out[96]) {
    (void)item;
    memset(out, 0, 96 * sizeof(u16));
}
void NitroPort_NoteRepelUsed(int item) {
    (void)item;
}
String *String_New(u32 maxsize, int heapID) {
    (void)maxsize;
    (void)heapID;
    if (k3_oom) {
        return NULL;
    }
    ++k3_live_strings;
    return calloc(1, sizeof(String));
}
void String_Delete(String *string) {
    if (string != NULL) {
        --k3_live_strings;
        free(string);
    }
}
void CopyU16ArrayToString(String *string, const u16 *src) {
    (void)string;
    (void)src;
}
void DialogBox_AddWindowToLayer3(BgConfig *bgConfig, Window *window, int layer) {
    (void)bgConfig;
    (void)layer;
    window->active = 1;
    ++k3_live_windows;
}
void DialogBox_LoadFrame(Window *window, Options *options) {
    (void)window;
    (void)options;
}
u8 DialogBox_PrintMessage(Window *window, String *text, Options *options, BOOL speedup) {
    (void)window;
    (void)text;
    (void)options;
    (void)speedup;
    return 0;
}
BOOL DialogBox_IsPrintFinished(u8 printer) {
    (void)printer;
    return k3_print_finished != 0;
}
void LoadUserFrameGfx1(BgConfig *bgConfig, int layer, u16 baseTile, u8 paletteNum, u8 frame,
                       int heapID) {
    (void)bgConfig;
    (void)layer;
    (void)baseTile;
    (void)paletteNum;
    (void)frame;
    (void)heapID;
}
struct ListMenu2D *Std_CreateYesNoMenu(BgConfig *bgConfig, const WindowTemplate *tmpl, u16 tileNum,
                                       u8 paletteNum, int heapID) {
    ListMenu2D *menu;
    (void)bgConfig;
    (void)tmpl;
    (void)tileNum;
    (void)paletteNum;
    (void)heapID;
    if (k3_oom) {
        return NULL;
    }
    menu = calloc(1, sizeof(*menu));
    menu->window = calloc(1, sizeof(Window));
    menu->window->active = 1;
    ++k3_live_windows;
    menu->live = 1;
    ++k3_live_menus;
    return menu;
}
int Handle2dMenuInput_DeleteOnFinish(struct ListMenu2D *menu, int heapID) {
    if (k3_menu_answer != LIST_NOTHING_CHOSEN) {
        Clear2dMenuWindowAndDelete(menu, heapID);
    }
    return k3_menu_answer;
}
void Clear2dMenuWindowAndDelete(struct ListMenu2D *menu, int heapID) {
    (void)heapID;
    if (menu == NULL) {
        return;
    }
    if (menu->window != NULL) {
        --k3_live_windows;
        free(menu->window);
    }
    --k3_live_menus;
    free(menu);
}
void ClearFrameAndWindow2(Window *window, BOOL dontCopyToVram) {
    (void)dontCopyToVram;
    if (window != NULL && window->active) {
        window->active = 0;
        --k3_live_windows;
    }
}
void RemoveWindow(Window *window) {
    if (window != NULL && window->active) {
        window->active = 0;
        --k3_live_windows;
    }
}
void AddWindowParameterized(BgConfig *bgConfig, Window *window, u8 bgId, u8 x, u8 y, u8 width,
                            u8 height, u8 paletteNum, u16 baseTile) {
    (void)bgConfig;
    (void)bgId;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)paletteNum;
    (void)baseTile;
    window->active = 1;
    ++k3_live_windows;
}
void DrawFrameAndWindow1(Window *window, BOOL dontCopyToVram, u16 baseTile, u8 paletteNum) {
    (void)window;
    (void)dontCopyToVram;
    (void)baseTile;
    (void)paletteNum;
}
void EraseFrameAndWindow1(Window *window, BOOL dontCopyToVram) {
    (void)window;
    (void)dontCopyToVram;
}
void FillWindowPixelBuffer(Window *window, u8 fillValue) {
    (void)window;
    (void)fillValue;
}
void CopyWindowToVram(Window *window) {
    (void)window;
}
u32 FontID_String_GetWidth(u32 fontId, String *string, u32 letterSpacing) {
    (void)fontId;
    (void)string;
    (void)letterSpacing;
    return 10;
}
u8 AddTextPrinterParameterizedWithColor(Window *window, u32 fontId, String *string, u32 x, u32 y,
                                        u32 textSpeed, u32 color, void *callback) {
    (void)window;
    (void)fontId;
    (void)string;
    (void)x;
    (void)y;
    (void)textSpeed;
    (void)color;
    (void)callback;
    return 0;
}
void LoadFontPal0(int location, u32 offset, int heapID) {
    (void)location;
    (void)offset;
    (void)heapID;
}
struct ListMenuCursor *ListMenuCursorNew(int heapID) {
    (void)heapID;
    return calloc(1, sizeof(ListMenuCursor));
}
void DestroyListMenuCursorObj(struct ListMenuCursor *cursor) {
    free(cursor);
}
void ListMenuUpdateCursorObj(struct ListMenuCursor *cursor, Window *window, u8 x, u8 y) {
    (void)cursor;
    (void)window;
    (void)x;
    (void)y;
}
BOOL PlaySE(u16 sndseq) {
    (void)sndseq;
    return TRUE;
}
void NitroPort_Terminate(void) {
    k3_terminated = 1;
}
void NitroPort_UseItemNext(int item) {
    (void)item;
}
int NitroPort_MenuClose(void) {
    k3_menu_closed = 1;
    return 1;
}
int NitroPort_MenuPress(int key) {
    return k3_menu_action != 0 ? k3_menu_action : key;
}
int NitroPort_MenuSlot(void) {
    return 0;
}
int NitroPort_MenuItem(void) {
    return 0;
}
void NitroPort_MenuTitle(unsigned short out[NITRO_PORT_MENU_TEXT]) {
    memset(out, 0, 32 * sizeof(unsigned short));
}
int NitroPort_MenuRow(int row, NitroPortMenuRow *out) {
    (void)row;
    (void)out;
    return 0;
}
void NitroPort_MenuReturned(int move) {
    (void)move;
}
void PaletteFadeUntilFinished(TaskManager *taskman) {
    (void)taskman;
}
void CallTask_FadeFromBlack(TaskManager *taskman) {
    (void)taskman;
}
void CallTask_FadeOutAndLeaveOverworld(TaskManager *taskman) {
    (void)taskman;
}
void CallTask_RestoreOverworld(TaskManager *taskman) {
    (void)taskman;
}
void CallTask_NamingScreen(TaskManager *taskman, int mode, int species, int length, int slot,
                           u16 *name, u16 *outState) {
    (void)taskman;
    (void)mode;
    (void)species;
    (void)length;
    (void)slot;
    (void)name;
    (void)outState;
}
MoveRelearnerArgs *MoveRelearner_New(int heapID) {
    ++k3_live_screens;
    return Heap_Alloc(heapID, sizeof(MoveRelearnerArgs));
}
u16 *MoveRelearner_GetEligibleLevelUpMoves(Pokemon *mon, int heapID) {
    (void)mon;
    return Heap_Alloc(heapID, 4 * sizeof(u16));
}
void MoveRelearner_LaunchApp(FieldSystem *field, MoveRelearnerArgs *args) {
    (void)field;
    (void)args;
}
void MoveRelearner_Delete(MoveRelearnerArgs *args) {
    if (args != NULL) {
        --k3_live_screens;
    }
    Heap_Free(args);
}
int MoveSelectionResult_GetMoveSlot(void *screen) {
    (void)screen;
    return -1;
}
void PCBox_LaunchApp(FieldSystem *field, PCBoxArgs *args) {
    (void)field;
    (void)args;
}
void *LearnForgetMove_LaunchApp(int heapID, FieldSystem *field, u8 slot, int a) {
    (void)field;
    (void)slot;
    (void)a;
    ++k3_live_screens;
    return Heap_Alloc(heapID, 4);
}

/* ---- engine hooks the port glue calls ---- */
int NitroPort_CheatInWarp(void) {
    return k3_in_warp;
}
int NitroPort_MenuOpen(void) {
    return k3_menu_open;
}
BOOL NitroPort_PauseField(FieldSystem *field) {
    (void)field;
    ++k3_pause_calls;
    if (k3_pause_field) {
        k3_map_objects_paused = 1;
    }
    return k3_pause_field;
}
void NitroPort_Log(const char *fmt, ...) {
    (void)fmt;
}
