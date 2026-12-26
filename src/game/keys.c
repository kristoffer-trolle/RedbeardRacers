#include "keys.h"
#include "../platform/platform.h"
#include <string.h>
#include "lang.h"

static const char *k_tok[] = {"A", "B", "X", "Y", "FIRE", "WPN", "R", "PU", "TAUNT", "START", "HELP", "BACK", "MOVE", "CAM", "UPDOWN", "PAUSE", "QUIT", "GAS", "REV", "HB", "TURN"};
enum { NTOK = (int)(sizeof k_tok / sizeof k_tok[0]) };
static const char *k_names[CTRL_COUNT][NTOK] = { /* (TURN, 22-12: the car builder turns a brick - never the {Y} button: the 3DS's Y
                                                      * is TAUNT too, it turned the brick and left) */
    /* PC keyboard */
    {"SPACE", "SHIFT", "E", "Q", "F", "TAB", "G", "THE KEY LEFT OF 1", "T", "ENTER", "F1", "ESC", "W A S D", "I J K L", "W/S", "ESC", "Q", "W", "S", "SHIFT", "T"},
    /* PC pad (Xbox layout) */
    {"A", "LT", "Y", "B", "RT", "D-PAD LEFT/RIGHT", "RB", "D-PAD UP/DOWN", "X", "", "SELECT", "", "LEFT STICK", "RIGHT STICK", "D-PAD UP/DOWN", "START", "B", "RT", "LT", "B", "X"},
    /* GameCube pad */
    {"A", "B", "Y", "B", "R", "D-PAD RIGHT", "L", "D-PAD UP", "X", "", "", "", "STICK", "C-STICK", "STICK UP/DOWN", "START", "X", "R", "L", "B", "X"},
    /* Wii Remote + Nunchuk */
    {"A", "Z", "C", "1", "B", "+", "2", "MINUS", "1", "", "", "HOME", "NUNCHUK STICK", "D-PAD", "STICK UP/DOWN", "HOME", "HOME", "STICK UP", "STICK DOWN", "Z", "2"},
    /* Wii Remote alone, held sideways */
    {"2", "B", "A", "", "1", "+", "", "MINUS", "", "", "", "HOME", "D-PAD", "", "D-PAD", "HOME", "HOME", "D-PAD", "D-PAD", "B", ""},
    /* 3DS (old): no C-stick / ZL / ZR - the camera turns by dragging on the touch screen */
    {"A", "B", "X", "Y", "R", "D-PAD RIGHT", "L", "D-PAD UP", "Y", "", "SELECT", "START", "CIRCLE PAD", "THE TOUCH SCREEN", "D-PAD UP/DOWN", "START", "Y", "R", "L", "B", "L"},
    /* New 3DS: C-stick camera, ZR gas, ZL brake */
    {"A", "B", "X", "Y", "R", "D-PAD RIGHT", "L", "D-PAD UP", "Y", "", "SELECT", "START", "CIRCLE PAD", "C-STICK", "D-PAD UP/DOWN", "START", "Y", "R / ZR", "L / ZL", "B", "L"},
};

const char *key_name(const char *token) {
    int c = plat_ctrl();
    const char *ov = TESTENV("BRW_CTRL"); /* test: show the names of another controller */
    if (ov) c = ov[0] - '0';
    if (c < 0 || c >= CTRL_COUNT) c = 0;
    for (int i = 0; i < NTOK; i++)
        if (!strcmp(k_tok[i], token)) return lang_tr(k_names[c][i]);
    return "";
}

void key_text(char *out, int n, const char *fmt) {
    int o = 0;
    fmt = lang_tr(fmt); /* (the text before its {KEY}s are filled in is the key - lang.c) */
    for (const char *p = fmt; *p && o < n - 1;) {
        if (*p == '{') {
            const char *e = strchr(p, '}');
            if (e && e - p < 12) {
                char tok[16];
                memcpy(tok, p + 1, (size_t)(e - p - 1));
                tok[e - p - 1] = 0;
                const char *nm = key_name(tok);
                if (!nm[0]) nm = "-";
                for (; *nm && o < n - 1; nm++) out[o++] = *nm;
                p = e + 1;
                continue;
            }
        }
        out[o++] = *p++;
    }
    out[o] = 0;
}
