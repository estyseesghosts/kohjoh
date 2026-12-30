/* Host regression for K3's field glue: Shaymin copy-first deposit,
 * Heap_AllocAtEnd guards, and Repel env teardown on task destruction.
 * Compiled against the REAL src/game port files (or their pre-fix mutants)
 * with tests/native/hgss_glue_stubs replacing the decomp API. */
#include "game_api.h"
#include "global.h"

#include <assert.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <nitro_port_cheats.h>
#include <nitro_port_menu.h>

extern int NitroPort_GameBoxMon(int slot);
extern int NitroPort_GameOpenMenu(void *field_system);
extern void NitroPort_GameAskRepel(void *field_system, int item);

SaveData *k3_save(void);
void k3_reset(void);
void k3_fill_boxes(int free_slots);
TaskManager *k3_task(void);
FieldSystem *k3_field(void);
int k3_party_form(int slot);
int k3_party_species(int slot);
int k3_party_count(void);
int k3_box_form(int index);
BOOL k3_run_task_frame(void);
void k3_destroy_task_chain(void);

extern int k3_oom, k3_boxes_free, k3_in_warp, k3_print_finished, k3_menu_answer, k3_pause_field,
    k3_live_allocs, k3_live_strings, k3_live_menus, k3_live_windows, k3_map_objects_paused,
    k3_task_created, k3_menu_open, k3_repel_used_item, k3_menu_closed, k3_terminated,
    k3_pause_calls, k3_destroy_calls, k3_live_screens, k3_menu_action, k3_app_running;

static jmp_buf s_crash;
static const char *s_scenario;

static void crash_handler(int sig) {
    (void)sig;
    longjmp(s_crash, 1);
}

static void scenario(const char *name) {
    s_scenario = name;
    if (setjmp(s_crash) != 0) {
        printf("FAIL %s: fault (NULL dereference on allocation failure)\n", name);
        exit(1);
    }
}

/* ------------------------------------------------------------ Shaymin */

static void shaymin_full_boxes(void) {
    scenario("shaymin: full boxes keep Sky Forme");
    k3_reset();
    k3_fill_boxes(0);
    k3_in_warp = 1;
    assert(k3_party_form(0) == 1);
    assert(NitroPort_GameBoxMon(0) == FALSE);
    assert(k3_party_count() == 2);
    assert(k3_party_species(0) == 492);
    assert(k3_party_form(0) == 1);
    puts("PASS shaymin: full boxes keep Sky Forme on the live mon");
}

static void shaymin_deposit_succeeds(void) {
    scenario("shaymin: deposit converts the copy, not the party mon");
    k3_reset();
    k3_fill_boxes(1);
    k3_in_warp = 1;
    assert(NitroPort_GameBoxMon(0) == TRUE);
    assert(k3_party_count() == 1);
    assert(k3_box_form(0) == 0); /* SHAYMIN_LAND */
    puts("PASS shaymin: deposited copy is Land Forme");
}

static void shaymin_guards(void) {
    scenario("shaymin: party/box preconditions refuse without mutation");
    k3_reset();
    k3_fill_boxes(1);
    k3_in_warp = 0;
    assert(NitroPort_GameBoxMon(0) == FALSE);
    assert(k3_party_form(0) == 1);
    k3_in_warp = 1;
    k3_save()->party.mons[0].box.held_item = 100; /* mail */
    assert(NitroPort_GameBoxMon(0) == FALSE);
    assert(k3_party_form(0) == 1);
    k3_save()->party.mons[0].box.held_item = 0;
    k3_save()->party.mons[1].hp = 0; /* no other fighter */
    assert(NitroPort_GameBoxMon(0) == FALSE);
    assert(k3_party_form(0) == 1);
    k3_save()->party.mons[1].hp = 50;
    k3_save()->flags->safari = TRUE;
    assert(NitroPort_GameBoxMon(0) == FALSE);
    assert(k3_party_form(0) == 1);
    puts("PASS shaymin: warp/mail/party/fighter guards leave the mon alone");
}

/* --------------------------------------------------- Heap_AllocAtEnd */

static void menu_oom(void) {
    scenario("menu: Heap_AllocAtEnd failure returns FALSE");
    k3_reset();
    k3_menu_open = 1;
    k3_oom = 1;
    assert(NitroPort_GameOpenMenu(k3_field()) == FALSE);
    assert(k3_task_created == 0);
    puts("PASS menu: OOM returns FALSE without a task");
}

static void repel_oom(void) {
    scenario("repel: Heap_AllocAtEnd failure creates no task");
    k3_reset();
    k3_oom = 1;
    NitroPort_GameAskRepel(k3_field(), 17);
    assert(k3_task_created == 0);
    assert(k3_pause_calls == 0);
    puts("PASS repel: OOM creates no task and never pauses the field");
}

/* ------------------------------------------------------- Repel teardown */

static int repel_until_menu(void) {
    int guard = 0;
    k3_print_finished = 1;
    while (k3_task() != NULL && guard++ < 20) {
        k3_run_task_frame();
        if (k3_live_menus > 0) {
            return 1;
        }
    }
    return 0;
}

static void repel_normal_completion(void) {
    scenario("repel: normal answer uses the item and frees every resource");
    k3_reset();
    NitroPort_GameAskRepel(k3_field(), 17);
    assert(k3_task_created == 1);
    assert(k3_run_task_frame() == FALSE); /* ASK_PAUSE */
    assert(k3_map_objects_paused == 1);
    assert(k3_live_windows == 1);
    assert(k3_live_strings == 1);
    k3_print_finished = 1;
    assert(k3_run_task_frame() == FALSE); /* ASK_PRINT -> deletes string */
    assert(k3_live_strings == 0);
    assert(k3_run_task_frame() == FALSE); /* ASK_OPEN_MENU */
    assert(k3_live_menus == 1);
    k3_menu_answer = 0;                  /* Yes */
    assert(k3_run_task_frame() == TRUE); /* ASK_ANSWER tears down */
    assert(k3_task() == NULL);
    assert(k3_repel_used_item == 1);
    assert(k3_map_objects_paused == 0);
    assert(k3_live_allocs == 0);
    assert(k3_live_strings == 0);
    assert(k3_live_menus == 0);
    assert(k3_live_windows == 0);
    puts("PASS repel: normal completion frees env, string, menu and window");
}

static void repel_teardown_on_destroy(void) {
    scenario("repel: task destruction frees env and unpauses the field");
    k3_reset();
    NitroPort_GameAskRepel(k3_field(), 17);
    assert(repel_until_menu() == 1);
    assert(k3_live_allocs == 1);
    assert(k3_live_menus == 1);
    assert(k3_live_windows == 2); /* dialog box + Yes/No window */
    assert(k3_map_objects_paused == 1);
    /* Warp or battle teardown destroys the task chain without an answer. */
    k3_destroy_task_chain();
    assert(k3_destroy_calls == 1);
    assert(k3_live_allocs == 0);
    assert(k3_live_strings == 0);
    assert(k3_live_menus == 0);
    assert(k3_live_windows == 0);
    assert(k3_map_objects_paused == 0);
    assert(k3_repel_used_item == 0);
    puts("PASS repel: task destruction releases env, menu, window and pause");
}

/* ------------------------------------------------------ Menu teardown */

/* Open the menu and let its first (MENU_PAUSE) frame run. */
static void menu_shown(void) {
    k3_reset();
    k3_menu_open = 1;
    assert(NitroPort_GameOpenMenu(k3_field()) == TRUE);
    assert(k3_task_created == 1);
    assert(k3_run_task_frame() == FALSE);
    assert(k3_map_objects_paused == 1);
    assert(k3_live_windows == 1);
    assert(k3_live_allocs == 1);
}

static void menu_normal_completion(void) {
    scenario("menu: closing frees env, window and pause");
    menu_shown();
    gSystem.newKeys = PAD_BUTTON_SELECT;
    assert(k3_run_task_frame() == TRUE);
    assert(k3_task() == NULL);
    assert(k3_destroy_calls == 1);
    assert(k3_menu_closed == 1);
    assert(k3_map_objects_paused == 0);
    assert(k3_live_allocs == 0);
    assert(k3_live_windows == 0);
    puts("PASS menu: normal close frees env, window and pause");
}

static void menu_teardown_on_destroy(void) {
    scenario("menu: task destruction frees env, window and pause");
    menu_shown();
    /* Warp or battle teardown destroys the task chain without a button. */
    k3_destroy_task_chain();
    assert(k3_destroy_calls == 1);
    assert(k3_map_objects_paused == 0);
    assert(k3_live_allocs == 0);
    assert(k3_live_windows == 0);
    assert(k3_menu_closed == 0);
    puts("PASS menu: task destruction releases env, window and pause");
}

static void menu_destroy_in_screen(void) {
    scenario("menu: destruction inside a game screen frees screen, moves and env");
    menu_shown();
    k3_menu_action = NITRO_PORT_MENU_RELEARN;
    gSystem.newKeys = PAD_BUTTON_A;
    assert(k3_run_task_frame() == FALSE); /* MENU_SHOWN -> MENU_LEAVE, hides window */
    assert(k3_live_windows == 0);
    assert(k3_run_task_frame() == FALSE); /* MENU_LEAVE -> MENU_IN_SCREEN */
    assert(k3_live_screens == 1);
    assert(k3_live_allocs == 3); /* menu env + screen + moves */
    k3_destroy_task_chain();
    assert(k3_destroy_calls == 1);
    assert(k3_live_allocs == 0);
    assert(k3_live_screens == 0);
    assert(k3_live_windows == 0);
    assert(k3_map_objects_paused == 0);
    puts("PASS menu: destruction in screen releases screen, moves and env");
}

static void menu_return_from_screen(void) {
    scenario("menu: returning from a screen keeps the teardown idempotent");
    menu_shown();
    k3_menu_action = NITRO_PORT_MENU_RELEARN;
    gSystem.newKeys = PAD_BUTTON_A;
    assert(k3_run_task_frame() == FALSE); /* MENU_LEAVE */
    assert(k3_run_task_frame() == FALSE); /* MENU_IN_SCREEN */
    k3_app_running = 0;
    assert(k3_run_task_frame() == FALSE); /* MENU_IN_SCREEN -> MENU_RETURN */
    assert(k3_run_task_frame() == FALSE); /* MENU_RETURN: finish_screen */
    assert(k3_live_screens == 0);
    assert(k3_run_task_frame() == FALSE); /* MENU_BACK: show */
    assert(k3_live_windows == 1);
    gSystem.newKeys = PAD_BUTTON_SELECT;
    assert(k3_run_task_frame() == TRUE); /* close */
    assert(k3_destroy_calls == 1);
    assert(k3_live_allocs == 0);
    assert(k3_live_windows == 0);
    assert(k3_map_objects_paused == 0);
    puts("PASS menu: screen return and close leave no live resources");
}

int main(void) {
    signal(SIGSEGV, crash_handler);
    signal(SIGBUS, crash_handler);
    shaymin_full_boxes();
    shaymin_deposit_succeeds();
    shaymin_guards();
    menu_oom();
    repel_oom();
    repel_normal_completion();
    repel_teardown_on_destroy();
    menu_normal_completion();
    menu_teardown_on_destroy();
    menu_destroy_in_screen();
    menu_return_from_screen();
    puts("k3_glue_test: PASS");
    return 0;
}
