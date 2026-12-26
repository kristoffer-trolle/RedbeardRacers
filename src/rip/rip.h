/* The ripper in C (the same output as tools/ripper/rip.py --target pc + tools/head/make_head.py, byte for byte): the
 * player's own LEGO Racers disc files -> the game's data, made on the device itself (the Android TV build), and the
 * data folder packed into pack.bin (tools/make_pack.py). Uses malloc (never in the frame loop: only before the game). */
#ifndef RIP_H
#define RIP_H

/* where the work is: step (a short English word for the log) and 0..1 of it. Called often: keep the screen alive in it */
typedef void (*RipProgress)(const char *step, float frac);

/* src: a folder with data1.cab + data1.hdr (any case), or a .iso; out: the folder the data is written to (created).
 * 0 = done, else err holds why */
int rip_disc(const char *src, const char *out, RipProgress cb, char *err, int errn);

/* every mono 16-bit sound (BRA1) under dir -> 4-bit ADPCM (BRA2), in place (tools/bra_adpcm.c) */
void rip_adpcm(const char *dir);

/* make_pack.py: the files under roots[] (a later root wins a file both have; music/, radio/ and load/ stay out) -> out/pack.bin.
 * used: the text of used_files.txt (NULL = every file). 0 = done */
int rip_pack(const char *const *roots, int nroots, const char *used, const char *out, RipProgress cb, char *err, int errn);

#endif
