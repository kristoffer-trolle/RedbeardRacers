/* Three languages (21-12-2026): Danish, English, Chinese - chosen in a little menu before anything is loaded (lang_choose),
 * fixed until the game is started again.
 *
 * Text: the code's own language is English - every text the player sees is written T("ENGLISH TEXT") (looked up once per
 * call site, then cached) or lang_tr(text) (a text from a table). The translations are data: <data>/lang/da.txt and
 * <data>/lang/zh.txt, one "english<TAB>translation" per line (repo: lang/ (*.txt); tools/lang/check.py checks them against the code,
 * tools/lang_font.py copies them into the data folders). Every text drawn goes through lang_tr (font.c, icons.c, keys.c), so a
 * table of texts needs no T(); a format string does (translate it before printf fills it in).
 * Chinese characters: <data>/lang/zh_font.bin (tools/lang_font.py, only the characters the translation uses).
 *
 * Sound: a file that is spoken or sung has the language in its name, before the extension - lang_file() turns
 * "voices_tts/pir_n%d.bra" into "voices_tts/pir_n%d_en.bra" (a format string works too). Music without words has none. */
#ifndef BRW_LANG_H
#define BRW_LANG_H

#include <stddef.h>

#include "../core/arena.h"
#include "../core/base.h"

enum { LANG_DA, LANG_EN, LANG_ZH, LANG_COUNT };
extern int g_lang;

const char *lang_code(void); /* "da" / "en" / "zh" */
/* the language menu (before the loading screen; nothing is read from the data first). BRW_LANG=da|en|zh skips it;
 * so does a test run (BRW_SHOT) - Danish then, as before. Remembers the choice for the next start (the cursor starts there). */
void lang_choose(void);
/* the chosen language's texts (+ the Chinese glyphs) into the arena - once, before the first T() */
void lang_load(Arena *a, const char *root);

const char *lang_tr(const char *en); /* the translation (or the English text itself) */
#define T(s) (__extension__({ static const char *t_; t_ ? t_ : (t_ = lang_tr(s)); }))

/* texts built into the world (shop signs, the police car's door, the demonstrators' boards ...): Latin ones stay block letters;
 * one with Chinese characters becomes a small texture - white characters on clear (tinted by the vertex colour), one per text
 * (the same text again: the same texture). u1/v1: the part of it the text fills; *aspect = width / height of that part. */
int lang_has_cjk(const char *s);
u32 lang_sign_tex(const char *s, f32 *u1, f32 *v1, f32 *aspect);

/* "dir/name.ext" -> "dir/name_<code>.ext" in out (returns out) */
const char *lang_file(char *out, size_t n, const char *path);

#endif
