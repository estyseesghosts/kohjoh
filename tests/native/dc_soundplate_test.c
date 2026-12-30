/*
 * dc_soundplate_test.c: host reproduction of the dark-cave field crash.
 *
 * The Python driver splices the REAL upstream functions from
 * tests/native/dc_mutants/ (and a copy with the 2024 patch applied) into
 * DC_EXCERPTS below: the map-slot lookup, FieldSystem_GetSoundplateAt,
 * GetLocalSoundplateID, FieldSystem_SoundplateIsActive and
 * FieldSystem_ProcessSoundplateAtCoords. Everything else here is a minimal
 * type/constant/stub frame so those functions compile on the host.
 *
 * Crash record being reproduced (thread 1ffae000, kohjoh soulsilver):
 *   pc 0x00133038 = FieldSystem_ProcessSoundplateAtCoords+0x2c
 *   instruction  ldrh lr, [r6, #2]   (soundplateStruct->dataSize)
 *   r6 = 0 (NULL from FieldSystem_GetSoundplateAt), far = 0x00000002
 *   r4 = 0x0000003a (x = 58), r8 = 0xfffffffd (z = -3)
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int BOOL;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;

#define TRUE 1
#define FALSE 0
#define GF_ASSERT(...) ((void)0)
#define MAP_LOAD_NUM_SLOTS 4
#define MAP_TILES_COUNT_X 32
#define MAP_TILES_COUNT_Z 32
#define MAP_QUADRANT_TOP_LEFT 0
#define MAP_QUADRANT_TOP_RIGHT 1
#define MAP_QUADRANT_BOTTOM_LEFT 2
#define MAP_QUADRANT_BOTTOM_RIGHT 3

#define ENVIRONMENT_SOUND_NONE (-1)
#define ENVIRONMENT_SOUND_NONE_UNK2 (-2)
#define ENVIRONMENT_SOUND_NONE_UNK3 (-3)
#define SEQ_SE_GS_N_SESERAGI 3101
#define SEQ_SE_GS_N_HUUSHA 3102
#define SEQ_SE_GS_N_UMIBE 3103
#define SEQ_SE_GS_N_HASHIRA 3104
#define SEQ_SE_GS_N_UZUSIO 3105
#define SEQ_SE_GS_N_TAKI 3106
#define SEQ_SE_GS_N_YOUGAN 3107
#define SEQ_SE_GS_N_KANSEI 3108
#define SEQ_SE_GS_N_KITEKI 3109
#define SEQ_SE_GS_KABIGON_IBIKI 3110
#define SEQ_SE_GS_N_MOTER 3111
#define SEQ_SE_GS_N_KANE 3112
#define SEQ_SE_GS_KYOUHUU 3113
#define SEQ_SE_GS_N_ENGINE 3114
#define SEQ_SE_GS_N_HUNSUI 3115
#define SEQ_SE_GS_DENGEKIBARIA 3116
#define MAP_CIANWOOD_GYM 9001
#define MAP_VERMILION_GYM 9002

typedef struct SaveData SaveData;
typedef struct SaveVarsFlags SaveVarsFlags;
typedef struct SaveLocalFieldData SaveLocalFieldData;
typedef struct Location {
    u32 mapId;
} Location;

/* Verbatim layout from build/upstream/include/field/field_control.h. */
typedef struct Soundplate {
    u8 soundplateSoundID;
    u8 volumeIndex;
    u8 unk2;
    u8 unk3;
    u8 x;
    u8 z;
    u8 xBounds;
    u8 zBounds;
} Soundplate;

typedef struct SoundplateStruct {
    u8 unk0[2];
    u16 dataSize;
    Soundplate soundplates[];
} SoundplateStruct;

_Static_assert(offsetof(SoundplateStruct, dataSize) == 2, "fault offset changed");
_Static_assert(sizeof(Soundplate) == 8, "soundplate stride changed");

/* A loaded map window holds a SoundplateStruct followed by plate records. */
typedef struct Map {
    u8 matrixIndex;
    u8 permissionBytes;
    SoundplateStruct soundplates[];
} Map;

typedef struct MapLoadManager {
    u8 currentMapSlot;
    int width;
    int height;
    u32 stride;
    int currentMatrixIndex;
    Map *maps[MAP_LOAD_NUM_SLOTS];
} MapLoadManager;

typedef struct FieldSystem {
    MapLoadManager *mapLoadManager;
    s32 environmentSoundState;
    SaveData *saveData;
} FieldSystem;

static int s_stop_calls, s_moves, s_play_calls, s_bgm_volume, s_se_volume;

static void StopSE(u16 seq, u8 frames) {
    (void)seq;
    (void)frames;
    s_stop_calls++;
}

static void GF_SndHandleMoveVolume(u8 handle, u8 volume, u16 frames) {
    (void)frames;
    s_moves++;
    if (handle == 0) {
        s_bgm_volume = volume;
    } else {
        s_se_volume = volume;
    }
}

static void PlaySE(u16 seq) {
    (void)seq;
    s_play_calls++;
}

static void PlaySEWithFieldBank(u16 seq) {
    (void)seq;
    s_play_calls++;
}

static SaveVarsFlags *Save_VarsFlags_Get(SaveData *saveData) {
    (void)saveData;
    return NULL;
}

static SaveLocalFieldData *Save_LocalFieldData_Get(SaveData *saveData) {
    (void)saveData;
    return NULL;
}

static Location s_location = {0};

static Location *LocalFieldData_GetCurrentPosition(SaveLocalFieldData *localFieldData) {
    (void)localFieldData;
    return &s_location;
}

static BOOL CheckDisabledCianwoodWaterfall(SaveVarsFlags *state) {
    (void)state;
    return FALSE;
}

static BOOL CheckSolvedLtSurgeGym(SaveVarsFlags *state) {
    (void)state;
    return FALSE;
}

static BOOL CheckBattledSnorlax(SaveVarsFlags *state) {
    (void)state;
    return FALSE;
}

static BOOL CheckRocketHideoutCleared(SaveVarsFlags *state) {
    (void)state;
    return FALSE;
}

static BOOL CommState_SetError(int err) {
    (void)err;
    return FALSE;
}

static void GF_AssertFail(void) {
    abort();
}

/* DC_EXCERPTS */

static Map *new_map(int matrixIndex) {
    Map *map = calloc(1, sizeof(Map) + sizeof(SoundplateStruct) + 8 * sizeof(Soundplate));

    if (map == NULL) {
        abort();
    }
    map->matrixIndex = matrixIndex;
    map->soundplates->dataSize = 0;
    return map;
}

static void reset_counters(void) {
    s_stop_calls = 0;
    s_moves = 0;
    s_play_calls = 0;
    s_bgm_volume = -1;
    s_se_volume = -1;
}

/* A loaded map window (cell 5 on a 2x4 matrix) whose cells do not include
 * the avatar's out-of-window coordinate; matches the crash's NULL lookup. */
static const int s_loaded_matrix_indices[MAP_LOAD_NUM_SLOTS] = {2, 3, 5, 6};

static void setup_cave(FieldSystem *fs) {
    int i;

    memset(fs, 0, sizeof(*fs));
    fs->mapLoadManager = calloc(1, sizeof(MapLoadManager));
    if (fs->mapLoadManager == NULL) {
        abort();
    }
    fs->mapLoadManager->width = 2;
    fs->mapLoadManager->height = 4;
    fs->mapLoadManager->stride = 64;
    fs->mapLoadManager->currentMatrixIndex = 5;
    fs->mapLoadManager->currentMapSlot = 3;
    fs->environmentSoundState = 0x1234; /* stale environment sound from the previous map */
    for (i = 0; i < MAP_LOAD_NUM_SLOTS; i++) {
        fs->mapLoadManager->maps[i] = new_map(s_loaded_matrix_indices[i]);
    }
}

int main(void) {
    FieldSystem fs;

    /* 1. Exact crash registers: x = 0x3a, z = -3, unloaded matrix cell. */
    setup_cave(&fs);
    reset_counters();
    FieldSystem_ProcessSoundplateAtCoords(&fs, 58, -3);
    if (fs.environmentSoundState != ENVIRONMENT_SOUND_NONE || s_stop_calls != 1 ||
        s_bgm_volume != 128) {
        fprintf(stderr, "FAIL negative-coordinate case: state %d stops %d bgm %d\n",
                fs.environmentSoundState, s_stop_calls, s_bgm_volume);
        return 1;
    }
    printf("PASS negative-coordinate case (x=58, z=-3)\n");

    /* 2. Positive out-of-window coordinate (far below the loaded cells). */
    setup_cave(&fs);
    reset_counters();
    FieldSystem_ProcessSoundplateAtCoords(&fs, 58, 128);
    if (fs.environmentSoundState != ENVIRONMENT_SOUND_NONE || s_stop_calls != 1 ||
        s_bgm_volume != 128) {
        fprintf(stderr, "FAIL out-of-window case: state %d stops %d bgm %d\n",
                fs.environmentSoundState, s_stop_calls, s_bgm_volume);
        return 1;
    }
    printf("PASS out-of-window case (x=58, z=128)\n");

    /* 3. Loaded window with a real soundplate: existing behavior intact. */
    setup_cave(&fs);
    reset_counters();
    fs.mapLoadManager->maps[3]->soundplates->dataSize = 8;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].soundplateSoundID =
        SOUNDPLATE_SOUND_WATER_FLOW;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].volumeIndex =
        SOUNDPLATE_VOLUME_RANGE_CLOSE;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].x = 0;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].z = 0;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].xBounds = 31;
    fs.mapLoadManager->maps[3]->soundplates->soundplates[0].zBounds = 31;
    FieldSystem_ProcessSoundplateAtCoords(&fs, 37, 70);
    if (s_play_calls != 1 || fs.environmentSoundState != SEQ_SE_GS_N_SESERAGI ||
        s_bgm_volume != 32) {
        fprintf(stderr, "FAIL loaded-soundplate case: plays %d state %d bgm %d\n", s_play_calls,
                fs.environmentSoundState, s_bgm_volume);
        return 1;
    }
    printf("PASS loaded-soundplate case (x=37, z=70)\n");
    printf("dc_soundplate_test: PASS\n");
    return 0;
}
