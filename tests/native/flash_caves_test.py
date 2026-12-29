"""Run the patched Flash weather and draw paths with host spies.

Pass the path to an applied pokeheartgold tree. No ROM assets are read.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

field = Path(sys.argv[1]) / "src/field"
weather = (field / "weather_manager.c").read_text()
draw = (field / "field_flash_darkness.c").read_text()
tasks = weather[weather.index("static void Flash_SetFog("):
                weather.index("static void WeatherTask_LowLight(SysTask *task, void *data) {")]
start = draw.index("static void FlashDarknessEffect_Draw(FieldEffect *effect, void *state) {")
render = draw[start:draw.index("\n}", start) + 2]

setup = r"""
#include <assert.h>
#define SDK_PORT_3DS
#define FALSE 0
#define TRUE 1
#define FX32_ONE 4096
typedef int SysTask, fx32, FieldEffect;
typedef struct { int m[9]; } MtxFx33;
typedef struct { int x,y,z; } VecFx32;
typedef struct { int renderObj; float scale; } Darkness;
typedef struct { struct { Darkness *darkness; } args; } FlashDarknessEffect;
typedef struct { int fog, playerAvatar; } FieldSystem;
typedef struct { FieldSystem *fieldSystem; } WeatherSystem;
typedef struct { FieldEffect *darkness; int scaleFrame, endStep; } WeatherFlashTaskData;
typedef struct {
    WeatherSystem *weatherSystem;
    WeatherFlashTaskData *taskData;
    int state, stopRequest, entry;
} WeatherWork;
enum { WEATHER_STATE_FADE_IN_INIT, WEATHER_STATE_FADE_IN, WEATHER_STATE_START_FULL,
       WEATHER_STATE_RUNNING, WEATHER_STATE_FADE_OUT, WEATHER_STATE_END,
       WEATHER_SYS_PROC_REQUEST_STOP, FLASH_END_FADE_OUT, FLASH_END_FADE_IN,
       FLASH_END_WAIT_FADE_IN, FLASH_END_GROW_LIGHT };
static Darkness mask;
static int fog, cheat, model, sides;
#define FlashDarkness_Show(...) (&model)
#define FlashDarkness_SetScale(effect, value) (mask.scale = (value))
#define Fog_Set(data, bits, enabled, ...) (fog = (bits) & 1 ? (enabled) : fog)
#define BeginNormalPaletteFade(...) ((void)0)
#define IsPaletteFadeFinished() 1
#define WeatherEntry_EndTask(...) ((void)0)
#define NitroPort_Cheat(...) cheat
#define FieldEffect_GetPosition(...) ((void)0)
#define GF3dRender_DrawModel(...) (++model)
#define FlashDarkness_DrawWideSides() (++sides)
"""

checks = r"""
static void check_draw(int expected) {
    FlashDarknessEffect state = { { &mask } };
    model = sides = 0;
    FlashDarknessEffect_Draw(0, &state);
    assert(model == expected && sides == expected);
}
int main(void) {
    FieldSystem field = {0};
    WeatherSystem weather = {&field};
    for (int lit = 0; lit <= 1; ++lit) {
        for (int full = 0; full <= 1; ++full) {
            WeatherFlashTaskData data = {0};
            WeatherWork work = {&weather, &data,
                full ? WEATHER_STATE_START_FULL : WEATHER_STATE_FADE_IN_INIT};
            mask.scale = 1;
            fog = 1;
            (lit ? WeatherTask_Flash2 : WeatherTask_Flash)(0, &work);
            assert(!fog);
            assert(mask.scale == (lit ? 4 : 1));
            check_draw(!lit);
            cheat = 1;
            check_draw(0);
            cheat = 0;
            check_draw(!lit);
            if (!lit) {
                work.state = WEATHER_STATE_FADE_OUT;
                data.endStep = FLASH_END_GROW_LIGHT;
                for (int i = 1; i <= 24; ++i) {
                    WeatherTask_Flash(0, &work);
                    assert(mask.scale == 1 + i / 8.0f);
                    check_draw(i < 24);
                }
                assert(work.state == WEATHER_STATE_END);
            }
        }
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "flash"
    subprocess.run([os.environ.get("CC", "gcc"), "-std=gnu11", "-O2", "-x", "c",
                    "-", "-o", exe], input=setup + tasks + render + checks,
                   text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS Flash cave fog, both entry paths, live toggles and 24 animation frames")
