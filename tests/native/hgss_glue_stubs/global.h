#ifndef K3_STUB_GLOBAL_H
#define K3_STUB_GLOBAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int64_t s64;
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define NELEMS(a) (sizeof(a) / sizeof((a)[0]))
#define PAD_BUTTON_A 0x001
#define PAD_BUTTON_B 0x002
#define PAD_BUTTON_SELECT 0x004
#define PAD_BUTTON_START 0x008
#define PAD_KEY_UP 0x040
#define PAD_KEY_DOWN 0x080
#define PAD_KEY_LEFT 0x020
#define PAD_KEY_RIGHT 0x010
#define PAD_PLUS_KEY_MASK 0x1000
#include "constants/pokemon.h"
#include "game_api.h"
#endif
