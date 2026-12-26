/* Platform layer: window/video, input, time, data path. */
#ifndef BRW_PLATFORM_H
#define BRW_PLATFORM_H

#include "../core/base.h"

enum {
    BTN_A = 1 << 0,     /* PC: Space   / Wii: A          */
    BTN_B = 1 << 1,     /* PC: LShift  / Wii: B          */
    BTN_X = 1 << 2,     /* PC: E       / Wii: 1 / Z      */
    BTN_Y = 1 << 3,     /* PC: Q       / Wii: 2 / C      */
    BTN_START = 1 << 4, /* PC: Enter   / Wii: +          */
    BTN_BACK = 1 << 5,  /* PC: Escape  / Wii: Home       */
    BTN_LEFT = 1 << 6,  /* d-pad                         */
    BTN_RIGHT = 1 << 7,
    BTN_UP = 1 << 8,
    BTN_DOWN = 1 << 9,
    BTN_L = 1 << 10, /* PC: Tab / Wii: minus */
    BTN_R = 1 << 11, /* PC: G   / Wii: Z     */
    BTN_PU = 1 << 14,     /* next power-up: PC ` (left of 1) / GC d-pad up / Wii - */
    BTN_PU_PREV = 1 << 15, /* previous power-up: GC d-pad down */
    BTN_WPN_PREV = 1 << 16, /* previous weapon: GC d-pad left (next = BTN_L: Tab / GC d-pad right / Wii +) */
    BTN_TAUNT = 1 << 13, /* PC: T / pad: left stick click / Wii + GC: d-pad up */
    BTN_HELP = 1 << 17, /* PC: F1 - the controls on the screen */
    BTN_FIRE = 1 << 12, /* PC: F / left Ctrl / left mouse, pad: right trigger / Wii: d-pad down, GC: R */
};

typedef struct {
    f32 lx, ly; /* move stick, -1..1 (PC: WASD) */
    f32 rx, ry; /* camera stick (PC: arrow keys / mouse) */
    u32 held, pressed;
    f32 gas, rev; /* analog triggers 0..1 (pad: RT / LT, GameCube: R / L) - in the car: speeder and brake/reverse */
    int triggers; /* the controller in use has them: the car is driven with them, not with the stick */
    int quit;
    int any; /* 18-12: ANY key / button / mouse button went down this frame (the title screen's "press any key") */
} Input;

int plat_init(const char *title, int w, int h);
/* 21-12: the chosen language ("da", "en", "zh"), set before plat_loading_start: the loading picture is loading_<code>.img
 * ("INDLÆSER" / "LOADING" / ...), else loading.img. Defined by each platform. */
extern char g_plat_lang[4];
void plat_loading_start(void); /* 21-12: the loading screen (slideshow) starts - after the language menu */
void plat_poll(Input *in);
void plat_swap(void);
void plat_fullscreen(int on); /* PC */
double plat_time(void); /* seconds */
void plat_size(int *w, int *h);
void plat_set_title(const char *title);
const char *plat_data_root(void);
void *plat_big_alloc(size_t size); /* one-time arena backing memory */
/* the controller used last: the button names on the screen follow it (game/keys.c) */
enum { CTRL_KEYBOARD, CTRL_PAD, CTRL_GC, CTRL_NUNCHUK, CTRL_REMOTE, CTRL_3DS, CTRL_N3DS, CTRL_COUNT }; /* (3DS: old / New 3DS) */
int plat_ctrl(void);
const char *plat_mem_note(void);    /* "" or a warning (memory the console did not have) */
size_t plat_big_avail(void);         /* how much plat_big_alloc can still give */
void *plat_small_alloc(size_t size);  /* Wii: MEM1 (24 MB, ~15 MB free after the code) - textures, music; PC: malloc; 3DS: linear heap */
void plat_rumble(f32 strength, f32 seconds); /* the controller in use rumbles (if it can) */
/* background work (round 45: SD card reads/writes off the frame loop - a whole radio tune read at once froze the Wii):
 * fn(arg) on a low-priority thread that runs while the game waits for the screen (Wii, 3DS); PC: at once.
 * One job at a time: 0 = the last one is still running (try again later). plat_bg_wait waits for it. */
int plat_bg_run(void (*fn)(void *), void *arg);
int plat_bg_busy(void);
void plat_bg_wait(void);
/* round 71: text typed on a real keyboard (PC; Wii/3DS: none). In text mode the letter keys are not game buttons (only
 * arrows, Enter, Esc) and do not count for the secret words; plat_text_char gives the next character (unicode, '\b' =
 * backspace) or 0 */
void plat_text_mode(int on);
u32 plat_text_char(void);
int plat_cheat(void); /* a secret word was just typed on the keyboard (PC) - which one (1, 2) once, else 0 */
const char *plat_getenv(const char *name); /* PC: getenv, Wii: <data>/../env.txt */
/* a test hook's value, looked up once per call site (the environment does not change while the game runs):
 * for checks inside the frame loop */
#define TESTENV(name) ({ static const char *tv_; static int td_; if (!td_) { tv_ = plat_getenv(name); td_ = 1; } tv_; })
void plat_shutdown(void);

#endif
