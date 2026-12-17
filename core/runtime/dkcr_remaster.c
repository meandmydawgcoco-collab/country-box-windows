// Country-Box Windows: player options for Donkey Kong Country Returns HD 1.1.0, from the fork's remaster list
// (docs/REMASTER.md). Each is a settings row (settings.c) stored in mp4.ini, applies live, and works through entry hooks
// on the game's own IL2CPP methods (rt_base.c rt_entry_hook_set), like dkcr_tools.c:
//
//   MP4_INFINITE_LIVES=1   no balloon (life) is taken when a Kong is lost: CPlayerState.RemoveFromInventory and
//                          AddToInventory with a negative count return at once for kItem_Life (11). (The HD layer's
//                          GameplayScoreController.RemoveBalloon is never called in a level: found in testing.)
//   MP4_SHAKE=0..100       camera shake in percent: CCameraShakerData.EvaluateShake(float time) runs, then its
//                          Vector3 (s0, s1, s2) is scaled; 0 skips it and returns no shake. (CameraShakerModule.
//                          CameraShaker.GenerateShake is never called in a level: found in testing.)
//   MP4_RESTART_KEY=1      Backspace, or both stick clicks on a gamepad, restarts the level being played:
//                          the call the pause menu's confirmed Retry makes (PausePanel.RetryLevelOnPanelClose):
//                          CGameState.StartTieWipeThenFinishGame(kTieWipeTravel_ToLevel,
//                          kFinishedGameValue_UnsuccessfulCompletion, the game state's own restart mode). Only while a
//                          level is being played, at most once in 3 seconds, and from the start of Main.Update: once a
//                          frame, before the game updates its objects. (GameplaySceneController.RestartLevel does
//                          nothing here: SceneController.Instance is null in a level. Found in testing.)
//
// The addresses are main+ offsets in 1.1.0, from the game's own global-metadata.dat (Il2CppDumper: type, method and
// field names). They were checked against dkcr_offsets.h, whose 1.1.0 SceneLoader.LoadSceneTieWipe (0x2385240) the
// dump gives at the same address. Version 1.0.0 gets none of these hooks (its offsets were not dumped), and logs why.
// Nothing here is game data: addresses only.
#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "cfg.h"
#include "cpu.h"
#include "host.h"
#include "gfx.h"
#include "input.h"
#include "platform/platform.h"
#include "ui/menu.h"

int gfx_window_focused(void);

#define OFF_INV_REMOVE 0x2C58C00ull       // CPlayerState.RemoveFromInventory(EItemType item, int value)
#define OFF_INV_ADD 0x2C58780ull          // CPlayerState.AddToInventory(EItemType item, int value)
#define ITEM_LIFE 11                      // EItemType.kItem_Life
#define OFF_GENERATE_SHAKE 0x2C72B40ull   // CCameraShakerData.EvaluateShake(float time) -> Vector3
#define OFF_MODULE_UPDATE 0x4930540ull    // ScriptObjectModuleWithUpdateBase<T>.ISOF_Update() (shared generic code)
#define OFF_MAIN_UPDATE 0x2965C00ull      // Main.Update() (MonoBehaviour, once a frame)
#define OFF_FINISH_GAME 0x2B6EDD0ull      // CGameState.StartTieWipeThenFinishGame(ETieWipeTravel, EFinishedGameValue, ERestartMode)
#define SLOT_GAME_STATE_CLASS 0x69598E8ull   // metadata slot: the Il2CppClass* whose static at +8 is the CGameState
#define CLASS_STATICS 0xB8                // Il2CppClass.static_fields (as dkcr_tools.c)
#define GAME_STATE_RESTART_MODE 0x20      // CGameState.mRestartMode
#define PAD_STICK_L (1ull << 4)
#define PAD_STICK_R (1ull << 5)

static uint64_t g_main;

// The three settings, read again when mp4.ini changes (the menu writes it).
static struct { unsigned seen; int lives, shake, restart; } S = {~0u, 0, 100, 1};
static void settings_now(void) {
    unsigned v = cfg_version();
    if (v == S.seen) return;
    S.seen = v;
    S.lives = cfg_bool("MP4_INFINITE_LIVES");
    S.shake = cfg_int("MP4_SHAKE");
    if (S.shake < 0) S.shake = 0;
    if (S.shake > 100) S.shake = 100;
    S.restart = cfg_bool("MP4_RESTART_KEY");
}

// arg: 1 for AddToInventory (only a negative count takes lives), 0 for RemoveFromInventory.
static int hook_inventory(Cpu *c, void *arg) {
    if ((uint32_t)c->x[1] != ITEM_LIFE) return 0;
    int32_t value = (int32_t)(uint32_t)c->x[2];
    if (arg && value >= 0) return 0;
    settings_now();
    if (!S.lives) return 0;
    static int told;
    if (!told++) rt_log("remaster: infinite lives keeps a balloon (%s %d skipped)", arg ? "AddToInventory" : "RemoveFromInventory", value);
    return 1;
}

static float lane(const Cpu *c, int i) { float f; memcpy(&f, &c->v[i], sizeof f); return f; }
static void set_lane(Cpu *c, int i, float f) { c->v[i] = 0; memcpy(&c->v[i], &f, sizeof f); }

static __thread int g_in_shake;
static int hook_generate_shake(Cpu *c, void *arg) {
    (void)arg;
    if (g_in_shake) return 0;   // our own call below: run the game's body
    settings_now();
    if (S.shake >= 100) return 0;
    static int told;
    if (!told++) rt_log("remaster: camera shake at %d%%", S.shake);
    if (S.shake == 0) {
        for (int i = 0; i < 3; i++) set_lane(c, i, 0.0f);
        return 1;
    }
    g_in_shake = 1;
    rt_call(c, g_main + OFF_GENERATE_SHAKE, 2, c->x[0], c->x[1]);   // this, MethodInfo*; time stays in s0
    g_in_shake = 0;
    float k = (float)S.shake / 100.0f;
    for (int i = 0; i < 3; i++) set_lane(c, i, lane(c, i) * k);
    return 1;
}

// Backspace (game window in front) or both stick clicks, on the press only. The stick clicks are what the game was
// last given (input_last_buttons): a gamepad, a key bound to them, or a test script; never while the menu is open.
static int restart_pressed(void) {
    static int held;
    int now = gfx_window_focused() && !menu_is_open() && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_BACKSPACE];
    if ((input_last_buttons() & (PAD_STICK_L | PAD_STICK_R)) == (PAD_STICK_L | PAD_STICK_R)) now = 1;
    int press = now && !held;
    held = now;
    return press;
}

static int hook_module_update(Cpu *c, void *arg) {
    (void)c, (void)arg;
    dkcr_warp_poll();   // dkcr_tools.c: CB_WARP from a new game
    return 0;
}

// rt_call restores only lr and pc: the arguments of the function the hook sits on (x0 = this, ...) and every other
// register the called code uses are gone after it. A hook that calls game code and then lets the hooked function run
// (returns 0) puts them back first (found in testing: Main.Update ran with a stale this and crashed).
typedef struct { uint64_t x[32], nzcv; __uint128_t v[32]; } Regs;
static void regs_save(const Cpu *c, Regs *r) {
    memcpy(r->x, c->x, sizeof r->x), memcpy(r->v, c->v, sizeof r->v), r->nzcv = c->nzcv;
}
static void regs_restore(Cpu *c, const Regs *r) {
    memcpy(c->x, r->x, sizeof r->x), memcpy(c->v, r->v, sizeof r->v), c->nzcv = r->nzcv;
}

static uint64_t rdq(uint64_t a) {   // 0 for an unreadable or implausible pointer
    uint64_t v = 0;
    if (a < 0x1000 || (a & 7) || !plat_mem_read(a, &v, 8)) return 0;
    return v >= 0x1000 && v < (1ull << 39) && !(v & 7) ? v : 0;
}

static int hook_main_update(Cpu *c, void *arg) {
    (void)arg;
    settings_now();
    if (!S.restart || !restart_pressed()) return 0;
    static uint64_t last;   // frame of the last restart: one at a time, the tie wipe takes about a second
    uint64_t frame = gfx_stats().frames;
    if (last && frame - last < 180) return 0;
    if (!dkcr_in_level()) return 0;
    uint64_t gs = rdq(rdq(rdq(g_main + SLOT_GAME_STATE_CLASS) + CLASS_STATICS) + 8);
    if (!gs) return 0;
    uint32_t mode = 0;
    plat_mem_read(gs + GAME_STATE_RESTART_MODE, &mode, 4);
    rt_log("remaster: instant restart (restart mode %u)", mode);
    last = frame;
    Regs saved;
    regs_save(c, &saved);
    rt_call(c, g_main + OFF_FINISH_GAME, 5, gs, 0ull, 1ull, (uint64_t)mode, 0ull);   // ToLevel, UnsuccessfulCompletion
    regs_restore(c, &saved);   // Main.Update runs next with its own arguments
    return 0;
}

void dkcr_remaster_init(uint64_t main_base) {
    g_main = main_base;
    if (rt_program_id() != 0x01009D901BC56000ull) return;
    if (rt_game_version != 110) {
        rt_log("remaster: infinite lives, shake and instant restart need Returns HD 1.1.0 (this is %d)", rt_game_version);
        return;
    }
    rt_entry_hook_set(g_main + OFF_INV_REMOVE, hook_inventory, NULL);
    rt_entry_hook_set(g_main + OFF_INV_ADD, hook_inventory, (void *)1);
    rt_entry_hook_set(g_main + OFF_GENERATE_SHAKE, hook_generate_shake, NULL);
    rt_entry_hook_set(g_main + OFF_MODULE_UPDATE, hook_module_update, NULL);
    rt_entry_hook_set(g_main + OFF_MAIN_UPDATE, hook_main_update, NULL);
    settings_now();
    rt_log("remaster: ready (infinite lives %d, shake %d%%, restart key %d)", S.lives, S.shake, S.restart);
}
