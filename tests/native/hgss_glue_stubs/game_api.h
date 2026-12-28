/* Host-test stand-ins for the pokeheartgold decomp API used by kohjoh's
 * src/game port glue. Values are pinned to the pinned decomp's headers
 * (8cbb4a19 + patches/); the harness substitutes small in-memory models so the
 * REAL port .c files can be compiled and exercised on the host. */
#ifndef K3_GAME_API_H
#define K3_GAME_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
typedef int64_t s64;
typedef uint64_t u64;
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define NELEMS(a) (sizeof(a) / sizeof((a)[0]))

typedef struct BoxPokemon {
    u32 personality;
    int species;
    int form;
    u16 held_item;
} BoxPokemon;
struct Pokemon {
    BoxPokemon box;
    int exists;
    int checksum_failed;
    int level;
    int hp;
    int max_hp;
    int egg;
    int shiny;
};
typedef struct Pokemon Pokemon;
typedef struct Party {
    Pokemon mons[6];
    int count;
} Party;
typedef struct PCStorage {
    BoxPokemon mons[24 * 30];
} PCStorage;
typedef struct Bag Bag;
typedef struct Options Options;
typedef struct BgConfig BgConfig;
typedef struct String String;
typedef struct LocalMapObject LocalMapObject;
typedef struct MapObjectManager MapObjectManager;
typedef struct PlayerAvatar PlayerAvatar;
typedef struct PlayerProfile PlayerProfile;
typedef struct RoamerSaveData { u8 repel_steps; } RoamerSaveData;
typedef struct SaveVarsFlags { int safari, bug_contest, pal_park; } SaveVarsFlags;

typedef struct ListMenuCursor { int unused; } ListMenuCursor;

typedef struct Options { int unused; } Options;
typedef struct PlayerProfile { int unused; } PlayerProfile;
typedef struct Bag { int unused; } Bag;
typedef struct String { int live; } String;
typedef struct MapObjectManager { int unused; } MapObjectManager;
typedef struct PlayerAvatar { int unused; } PlayerAvatar;
typedef struct BgConfig { int unused; } BgConfig;
typedef struct WindowTemplate {
    u8 bgId, left, top, width, height, palette;
    u16 baseTile;
} WindowTemplate;
typedef struct Window {
    u16 bgId, left, top, width, height, paletteNum, baseTile;
    int active;
} Window;

typedef struct SaveData {
    Party party;
    PCStorage storage;
    struct Options *options;
    struct PlayerProfile *profile;
    struct SaveVarsFlags *flags;
    struct LocalFieldData *local;
    struct RoamerSaveData *roamers;
    Bag *bag;
} SaveData;
typedef struct { int mapId; } FieldPosition;
typedef struct LocalFieldData { FieldPosition position; } LocalFieldData;
typedef struct ListMenu2D {
    Window *window;
    int live;
} ListMenu2D;
typedef struct FieldSystem {
    SaveData *saveData;
    BgConfig *bgConfig;
    MapObjectManager *mapObjectManager;
    PlayerAvatar *playerAvatar;
    u8 menuInputState;
} FieldSystem;

struct TaskManager;
typedef BOOL (*TaskFunc)(struct TaskManager *taskman);
typedef struct TaskManager {
    struct TaskManager *prev;
    TaskFunc func;
    u32 state;
    void *env;
    void *ownedData;
    FieldSystem *fieldSystem;
    void *bgGoTo;
#ifdef SDK_PORT_3DS
    void (*envDestroy)(struct TaskManager *taskman, void *env);
#endif
} TaskManager;

typedef struct {
    u32 newKeys, newAndRepeatedKeys;
} SystemData;
extern SystemData gSystem;

enum PlayerMoveState { PLAYER_MOVE_STATE_NONE = 0, PLAYER_MOVE_STATE_END = 1 };
#define GF_BG_LYR_MAIN_3 3
#define HEAP_ID_FIELD1 4
#define HEAP_ID_FIELD2 11
#define HEAP_ID_FIELD3 32
#define HEAP_ID_3 3
#define LIST_NOTHING_CHOSEN (-1)
#define TEXT_SPEED_NOTRANSFER 0
#define MAKE_TEXT_COLOR(a, b, c) ((a) | ((b) << 4) | ((c) << 8))
#define NAME_SCREEN_POKEMON 0
#define MOVE_RELEARNER_RELEARN 0
#define ITEMATTR_HOLD_EFFECT_PARAM 10

typedef struct {
    Pokemon *mon;
    PlayerProfile *profile;
    Options *options;
    u16 *eligibleMoves;
    int type;
} MoveRelearnerArgs;
typedef struct {
    SaveData *saveData;
    u8 *menuInputStatePtr;
    int mode;
} PCBoxArgs;

/* ---- save / party / pokemon / boxes */
SaveData *SaveData_Get(void);
Party *SaveArray_Party_Get(SaveData *save);
PCStorage *SaveArray_PCStorage_Get(SaveData *save);
Bag *Save_Bag_Get(SaveData *save);
PlayerProfile *Save_PlayerData_GetProfile(SaveData *save);
Options *Save_PlayerData_GetOptionsAddr(SaveData *save);
SaveVarsFlags *Save_VarsFlags_Get(SaveData *save);
LocalFieldData *Save_LocalFieldData_Get(SaveData *save);
RoamerSaveData *Save_Roamers_Get(SaveData *save);
FieldPosition *LocalFieldData_GetCurrentPosition(LocalFieldData *data);
BOOL Save_VarsFlags_CheckSafariSysFlag(SaveVarsFlags *flags);
BOOL Save_VarsFlags_CheckBugContestFlag(SaveVarsFlags *flags);
BOOL Save_VarsFlags_CheckPalParkSysFlag(SaveVarsFlags *flags);
u8 *RoamerSave_GetRepelAddr(RoamerSaveData *roamer);
int Party_GetCount(const Party *party);
Pokemon *Party_GetMonByIndex(Party *party, int slot);
BOOL Party_RemoveMon(Party *party, int slot);
u32 GetMonData(Pokemon *mon, int attr, void *ptr);
u8 MonIsShiny(Pokemon *mon);
BoxPokemon *Mon_GetBoxMon(Pokemon *mon);
void CopyPokemonToPokemon(const Pokemon *src, Pokemon *dest);
void CopyPokemonToBoxPokemon(const Pokemon *src, BoxPokemon *dest);
void Mon_UpdateShayminForm(Pokemon *mon, int form);
void BoxMon_UpdateShayminForm(BoxPokemon *boxMon, int form);
BOOL PCStorage_PlaceMonInFirstEmptySlotInAnyBox(PCStorage *storage, BoxPokemon *boxMon);
BOOL ItemIdIsMail(u16 itemId);
s32 GetItemAttr(u16 itemId, u16 attrno, int heapID);
BOOL Bag_PocketNotEmpty(Bag *bag, int pocket);
int Bag_GetQuantity(Bag *bag, u16 itemId, int heapID);
BOOL Bag_AddItem(Bag *bag, u16 itemId, u16 quantity, int heapID);
BOOL Bag_UseUpItem(Bag *bag, u16 itemId, u16 quantity, BOOL teaching, int heapID);
u32 PlayerProfile_CountBadges(PlayerProfile *profile);
u32 PlayerProfile_GetMoney(PlayerProfile *profile);
void PlayerProfile_AddMoney(PlayerProfile *profile, u32 amount);
void HealParty(Party *party);
u16 ReadFromPersonalPmsNarc(u16 species);
#define POCKET_BALLS 3
#define HEAP_ID_3 3

/* ---- task / field / heap */
TaskManager *FieldSystem_CreateTask(FieldSystem *field, TaskFunc func, void *env);
FieldSystem *TaskManager_GetFieldSystem(TaskManager *taskman);
void *TaskManager_GetEnvironment(TaskManager *taskman);
void TaskManager_SetEnvDestroy(TaskManager *taskman,
                               void (*destroy)(TaskManager *taskman, void *env));
void TaskManager_Jump(TaskManager *taskman, TaskFunc func, void *env);
enum PlayerMoveState PlayerAvatar_GetPlayerMoveState(PlayerAvatar *avatar);
BOOL FieldSystem_ApplicationIsRunning(FieldSystem *field);
void MapObjectManager_UnpauseAllMovement(MapObjectManager *manager);
void MapObjectManager_PauseAllMovement(MapObjectManager *manager);
void *Heap_Alloc(int heapID, u32 size);
void *Heap_AllocAtEnd(int heapID, u32 size);
void Heap_Free(void *ptr);
void Heap_FreeExplicit(int heapID, void *ptr);
void MI_CpuClear8(void *dest, u32 size);

/* ---- windows, strings, sound */
void NitroPort_RepelPromptText(int item, u16 out[96]);
void NitroPort_NoteRepelUsed(int item);
String *String_New(u32 maxsize, int heapID);
void String_Delete(String *string);
void CopyU16ArrayToString(String *string, const u16 *src);
void DialogBox_AddWindowToLayer3(BgConfig *bgConfig, Window *window, int layer);
void DialogBox_LoadFrame(Window *window, Options *options);
u8 DialogBox_PrintMessage(Window *window, String *text, Options *options, BOOL speedup);
BOOL DialogBox_IsPrintFinished(u8 printer);
void LoadUserFrameGfx1(BgConfig *bgConfig, int layer, u16 baseTile, u8 paletteNum, u8 frame,
                       int heapID);
struct ListMenu2D *Std_CreateYesNoMenu(BgConfig *bgConfig, const WindowTemplate *tmpl,
                                       u16 tileNum, u8 paletteNum, int heapID);
int Handle2dMenuInput_DeleteOnFinish(struct ListMenu2D *menu, int heapID);
void Clear2dMenuWindowAndDelete(struct ListMenu2D *menu, int heapID);
void ClearFrameAndWindow2(Window *window, BOOL dontCopyToVram);
void RemoveWindow(Window *window);
void AddWindowParameterized(BgConfig *bgConfig, Window *window, u8 bgId, u8 x, u8 y,
                            u8 width, u8 height, u8 paletteNum, u16 baseTile);
void DrawFrameAndWindow1(Window *window, BOOL dontCopyToVram, u16 baseTile, u8 paletteNum);
void EraseFrameAndWindow1(Window *window, BOOL dontCopyToVram);
void FillWindowPixelBuffer(Window *window, u8 fillValue);
void CopyWindowToVram(Window *window);
u32 FontID_String_GetWidth(u32 fontId, String *string, u32 letterSpacing);
u8 AddTextPrinterParameterizedWithColor(Window *window, u32 fontId, String *string, u32 x,
                                        u32 y, u32 textSpeed, u32 color, void *callback);
void LoadFontPal0(int location, u32 offset, int heapID);
#define GF_PAL_LOCATION_MAIN_BG 0
struct ListMenuCursor *ListMenuCursorNew(int heapID);
void DestroyListMenuCursorObj(struct ListMenuCursor *cursor);
void ListMenuUpdateCursorObj(struct ListMenuCursor *cursor, Window *window, u8 x, u8 y);
BOOL PlaySE(u16 sndseq);
void NitroPort_Terminate(void);
void NitroPort_UseItemNext(int item);
void PaletteFadeUntilFinished(TaskManager *taskman);
void CallTask_FadeFromBlack(TaskManager *taskman);
void CallTask_FadeOutAndLeaveOverworld(TaskManager *taskman);
void CallTask_RestoreOverworld(TaskManager *taskman);
void CallTask_NamingScreen(TaskManager *taskman, int mode, int species, int length, int slot,
                           u16 *name, u16 *outState);
MoveRelearnerArgs *MoveRelearner_New(int heapID);
u16 *MoveRelearner_GetEligibleLevelUpMoves(Pokemon *mon, int heapID);
void MoveRelearner_LaunchApp(FieldSystem *field, MoveRelearnerArgs *args);
void MoveRelearner_Delete(MoveRelearnerArgs *args);
int MoveSelectionResult_GetMoveSlot(void *screen);
void PCBox_LaunchApp(FieldSystem *field, PCBoxArgs *args);
void *LearnForgetMove_LaunchApp(int heapID, FieldSystem *field, u8 slot, int a);

#endif
