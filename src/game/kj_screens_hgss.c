/*
 * kj_screens_hgss.c: the game's applications and their screen IDs.
 *
 * Applications are recognised by their template's init function, compared
 * against the game's own templates and init functions (weak: a symbol the
 * build lacks never matches). Reference: Unown's
 * soulsilver3ds/platform/ss3ds_widescreens.c, revalidated against this
 * pret/pokeheartgold revision's names.
 */
#include "kj_port.h"

#include <stddef.h>
#include <stdint.h>

/* OverlayManagerTemplate (include/overlay_manager.h): init, main, exit,
 * overlay ID. Only the init word is read. */
typedef struct app_template {
    const void *init, *main, *exit;
    uint32_t ovy;
} app_template;

typedef int (*app_fn)(void *, int *);

#define TEMPLATES(X)                                                                               \
    X(gOverlayTemplate_FieldMap, KJ_SCREEN_FIELD)                                                  \
    X(gOverlayTemplate_Battle, KJ_SCREEN_BATTLE)                                                   \
    X(gApplication_TitleScreen, KJ_SCREEN_TITLE)                                                   \
    X(gApplication_IntroMovie, KJ_SCREEN_INTRO)                                                    \
    X(gApp_MainMenu, KJ_SCREEN_MAIN_MENU)                                                          \
    X(gApplication_OakSpeech, KJ_SCREEN_OAK_SPEECH)                                                \
    X(gOverlayTemplate_PartyMenu, KJ_SCREEN_PARTY)                                                 \
    X(gOverlayTemplate_PokemonSummary, KJ_SCREEN_SUMMARY)

#define INITS(X)                                                                                   \
    X(Bag_Init, KJ_SCREEN_BAG)                                                                     \
    X(PCBox_Init, KJ_SCREEN_PC_BOX)                                                                \
    X(Pokedex_Init, KJ_SCREEN_POKEDEX)                                                             \
    X(Pokegear_Init, KJ_SCREEN_POKEGEAR)                                                           \
    X(PokegearMap_Init, KJ_SCREEN_GEAR_MAP)                                                        \
    X(PokegearPhone_Init, KJ_SCREEN_GEAR_PHONE)                                                    \
    X(PokegearRadio_Init, KJ_SCREEN_GEAR_RADIO)                                                    \
    X(PokegearConfigure_Init, KJ_SCREEN_GEAR_CONFIG)                                               \
    X(TrainerCardMainApp_Init, KJ_SCREEN_TRAINER_CARD)                                             \
    X(TrainerCardSignature_Init, KJ_SCREEN_TC_SIGNATURE)                                           \
    X(OptionsMenu_Init, KJ_SCREEN_OPTIONS)                                                         \
    X(FlyMap_Init, KJ_SCREEN_FLY_MAP)                                                              \
    X(ChooseStarter_Init, KJ_SCREEN_STARTER)                                                       \
    X(Credits_Init, KJ_SCREEN_CREDITS)                                                             \
    X(EasyChat_Init, KJ_SCREEN_EASY_CHAT)                                                          \
    X(NamingScreenApp_Init, KJ_SCREEN_NAMING)

#define X(sym, id) extern const app_template sym __attribute__((weak));
TEMPLATES(X)
#undef X
#define X(sym, id) extern int sym(void *, int *) __attribute__((weak));
INITS(X)
#undef X

uint32_t kj_port_classify_screen(const void *init) {
    if (init == NULL) {
        return KJ_SCREEN_UNKNOWN;
    }
#define X(sym, id)                                                                                 \
    if (&sym != NULL && sym.init == init) {                                                        \
        return id;                                                                                 \
    }
    TEMPLATES(X)
#undef X
#define X(sym, id)                                                                                 \
    if (sym != NULL && (const void *)sym == init) {                                                \
        return id;                                                                                 \
    }
    INITS(X)
#undef X
    return KJ_SCREEN_OTHER;
}
