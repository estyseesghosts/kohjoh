/* A pretend game answering the engine's NitroPort_Game* queries in the D4 host harness. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "compat/nitro/include/nitro_port_cheats.h"
#include "compat/nitro/include/nitro_port_menu.h"

void kj_log(const char *fmt, ...) {
    va_list args;

    va_start(args, fmt);
    (void)args;
    va_end(args);
}

static const int k_items[] = {450, 0};

int NitroPort_GamePartyCount(void) {
    return 0;
}

int NitroPort_GamePartyMon(int slot, NitroPortCheatMon *mon) {
    (void)slot;
    (void)mon;
    return 0;
}

int NitroPort_GameBoxMon(int slot) {
    (void)slot;
    return 0;
}

int NitroPort_GameItemCount(int item) {
    for (int i = 0; k_items[i] != 0; ++i) {
        if (k_items[i] == item) {
            return 3;
        }
    }
    return 0;
}

int NitroPort_GameHasBall(void) {
    return 0;
}

int NitroPort_GameBadges(void) {
    return 0;
}

int NitroPort_GameFirstStage(int species) {
    return species;
}

int NitroPort_GameMoney(void) {
    return 0;
}

void NitroPort_GameAddMoney(int amount) {
    (void)amount;
}

int NitroPort_GameAddItem(int item, int count) {
    (void)item;
    (void)count;
    return 0;
}

void NitroPort_GameHealParty(void) {
}

int NitroPort_GameRepelSteps(void) {
    return 0;
}

void NitroPort_GameSetRepelSteps(int steps) {
    (void)steps;
}

void NitroPort_GameAskRepel(void *field_system, int item) {
    (void)field_system;
    (void)item;
}

void NitroPort_GameMonName(int slot, unsigned short *out, int size) {
    char name[8];
    snprintf(name, sizeof(name), "Mon%d", slot);
    NitroPort_EncodeText(name, out, size);
}

void NitroPort_GameAreaName(int area, unsigned short *out, int size) {
    char name[16];
    snprintf(name, sizeof(name), "Area%d", area);
    NitroPort_EncodeText(name, out, size);
}
