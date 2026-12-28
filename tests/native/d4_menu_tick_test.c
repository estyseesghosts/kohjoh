/*
 * d4_menu_tick_test.c: A3#12 reproduction for D4 on kohjoh (decision 4).
 *
 * Links the REAL engine/src/cheats/menu.c (the s_menu state behind
 * NitroPort_MenuIsOpen) and a copy of the REAL decomp src/sys_task.c, either
 * pre-patch (from upstream.lock 8cbb4a19) or patched by our new 2023 patch.
 * The harness drives SysTaskQueue_RunTasks the way patched src/main.c does:
 * skipSimulation is NitroPort_MenuIsOpen() != 0 on the main queue, and FALSE
 * on the print queue. The menu task itself is a TaskManager task driven from
 * patched FieldSystem_Main, so it and input delivery keep ticking.
 *
 * Before the patch, a menu-open frame still delivers field/simulation ticks.
 * After the patch, those ticks are held while the menu is open, the menu's own
 * palette-fade support task still ticks, and closing the menu resumes both.
 */

#include "sys_task.h"

#include "app/cheats.h"
#include "compat/nitro/include/nitro_port_cheats.h"
#include "compat/nitro/include/nitro_port_menu.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern void SysTaskQueue_Init(SysTaskQueue *queue);
extern void NitroPort_SetButtons(u16 held, BOOL lidClosed);
extern void NitroPort_SetTouch(BOOL down, u16 x, u16 y);

static SysTask s_main_tasks[8], s_print_tasks[8];
static SysTask *s_main_stack[8], *s_print_stack[8];
static SysTaskQueue s_main, s_print;
static unsigned s_field_ticks, s_ui_ticks, s_input_deliveries, s_menu_draws, s_menu_key_polls;

static const int k_items[] = {450, 0};

int NitroPort_GameUsableItem(int index) {
    return k_items[index];
}

int NitroPort_GameMonDetails(int slot, NitroPortMonDetails *out) {
    (void)slot;
    memset(out, 0, sizeof(*out));
    return 1;
}

void NitroPort_GameMonMoveName(int slot, int move, unsigned short *out, int size) {
    (void)slot;
    (void)move;
    NitroPort_EncodeText("Tackle", out, size);
}

void NitroPort_GameSetMonNature(int slot, int nature, int which) {
    (void)slot;
    (void)nature;
    (void)which;
}

void NitroPort_GameForgetMove(int slot, int move) {
    (void)slot;
    (void)move;
}

int NitroPort_GameBoxesAllowed(void) {
    return 0;
}

int NitroPort_BackupMake(void) {
    return 0;
}

int NitroPort_BackupCount(void) {
    return 0;
}

void NitroPort_BackupName(int index, char *out, int size) {
    (void)index;
    snprintf(out, (size_t)size, "none");
}

int NitroPort_BackupIsAutomatic(int index) {
    (void)index;
    return 0;
}

int NitroPort_BackupPutBack(int index) {
    (void)index;
    return 0;
}

void NitroPort_SetButtons(u16 held, BOOL lidClosed) {
    (void)held;
    (void)lidClosed;
    ++s_input_deliveries;
}

void NitroPort_SetTouch(BOOL down, u16 x, u16 y) {
    (void)down;
    (void)x;
    (void)y;
}

static void simulation_task(SysTask *task, void *data) {
    (void)task;
    (void)data;
    ++s_field_ticks;
}

static void menu_ui_task(SysTask *task, void *data) {
    (void)task;
    (void)data;
    ++s_ui_ticks;
}

static void draw_menu(void) {
    unsigned short title[NITRO_PORT_MENU_TEXT];
    NitroPortMenuRow row;

    NitroPort_MenuTitle(title);
    assert(title[0] != 0);
    for (int i = 0; i < NITRO_PORT_MENU_ROWS && NitroPort_MenuRow(i, &row); ++i) {
        assert(row.left[0] != 0);
    }
    ++s_menu_draws;
}

static void poll_menu_keys(void) {
    ++s_menu_key_polls;
    (void)NitroPort_MenuPress(NITRO_PORT_MENU_KEY_DOWN);
}

/* Mirrors one frame of patched NitroMain plus the field's menu task. */
static void deliver_tick(void) {
    const BOOL held = (NitroPort_MenuIsOpen() != 0);

    NitroPort_SetButtons(0, FALSE);
#ifdef D4_HAS_MENU_UI_FLAG
    /* Patched src/main.c passes the menu query as skipSimulation. */
    SysTaskQueue_RunTasks(&s_main, held);
    SysTaskQueue_RunTasks(&s_print, FALSE);
#else
    (void)held;
    SysTaskQueue_RunTasks(&s_main);
    SysTaskQueue_RunTasks(&s_print);
#endif
    if (held) {
        draw_menu();
        poll_menu_keys();
    }
}

static void reset_counters(void) {
    s_field_ticks = s_ui_ticks = s_input_deliveries = s_menu_draws = s_menu_key_polls = 0;
}

int main(void) {
    char folder[] = "d4-menu-tick-XXXXXX";
    char path[512], cheats[] = "menu = on\n";
    FILE *file;
    SysTask *sim, *ui;

    assert(mkdtemp(folder) != NULL);
    snprintf(path, sizeof(path), "%s/cheats.txt", folder);
    file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(cheats, 1, sizeof(cheats) - 1, file) == sizeof(cheats) - 1);
    assert(fclose(file) == 0);
    kj_cheats_load(folder, "heartgold", 1);

    s_main.limit = 8;
    s_main.taskStack = s_main_stack;
    s_main.taskList = s_main_tasks;
    SysTaskQueue_Init(&s_main);
    s_print.limit = 8;
    s_print.taskStack = s_print_stack;
    s_print.taskList = s_print_tasks;
    SysTaskQueue_Init(&s_print);
    sim = SysTaskQueue_InsertTask(&s_main, simulation_task, NULL, 0);
    ui = SysTaskQueue_InsertTask(&s_main, menu_ui_task, NULL, 1);
    assert(sim != NULL && ui != NULL);
#ifdef D4_HAS_MENU_UI_FLAG
    /* Patched palette.c marks its fade task so menu transitions can finish. */
    SysTask_SetRunsWhileMenuOpen(ui);
#endif

    /* Before any menu, simulation and UI support tasks both tick. */
    assert(!NitroPort_MenuIsOpen());
    reset_counters();
    for (int i = 0; i < 5; ++i) {
        deliver_tick();
    }
    assert(s_field_ticks == 5 && s_ui_ticks == 5 && s_input_deliveries == 5);
    assert(s_menu_draws == 0 && s_menu_key_polls == 0);

    /* The A3#12 reproduction: open the real compat menu. */
    assert(NitroPort_MenuOpen());
    assert(NitroPort_MenuIsOpen());
    reset_counters();
    for (int i = 0; i < 10; ++i) {
        deliver_tick();
    }
    printf("repro: menu open, %u field ticks, %u UI ticks, %u menu draws, %u key polls\n",
           s_field_ticks, s_ui_ticks, s_menu_draws, s_menu_key_polls);
    fflush(stdout);
    assert(s_field_ticks == 0);
    assert(s_ui_ticks == 10);
    assert(s_input_deliveries == 10);
    assert(s_menu_draws == 10 && s_menu_key_polls == 10);
    puts("PASS menu open: simulation held, menu and its UI task still tick");

    /* Close the menu: simulation resumes without catch-up. */
    assert(NitroPort_MenuClose());
    assert(!NitroPort_MenuIsOpen());
    reset_counters();
    for (int i = 0; i < 5; ++i) {
        deliver_tick();
    }
    assert(s_field_ticks == 5 && s_ui_ticks == 5 && s_input_deliveries == 5);
    assert(s_menu_draws == 0 && s_menu_key_polls == 0);
    puts("PASS menu closed: simulation resumes with no catch-up");

    /* A second open/close cycle proves the view follows s_menu. */
    assert(NitroPort_MenuOpen());
    assert(NitroPort_MenuIsOpen());
    reset_counters();
    for (int i = 0; i < 3; ++i) {
        deliver_tick();
    }
    assert(s_field_ticks == 0 && s_ui_ticks == 3 && s_menu_draws == 3);
    assert(NitroPort_MenuClose());
    assert(!NitroPort_MenuIsOpen());
    reset_counters();
    deliver_tick();
    assert(s_field_ticks == 1 && s_ui_ticks == 1 && s_menu_draws == 0);
    puts("PASS second cycle: gating follows MenuOpen/MenuClose");

    remove(path);
    assert(rmdir(folder) == 0);
    puts("d4_menu_tick_test: PASS");
    return 0;
}
