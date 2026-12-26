/* The game's version: a release has a higher one than the last (tools/make_release.py puts it everywhere: the update list, the
 * APK, wii/meta.xml). Minor: new things and fixes; major: big changes (minor from 0 again).
 * BRW_DISC: the pack made from the player's own disc (pack.bin). One higher when a new version needs other files from the
 * disc than the last: the consoles cannot make that pack themselves, so the update stops there and says so. */
#ifndef BRW_VERSION_H
#define BRW_VERSION_H
#define BRW_VER_MAJOR 1
#define BRW_VER_MINOR 1
#define BRW_DISC 1
#define BRW_STR2(a) #a
#define BRW_STR(a) BRW_STR2(a)
#define BRW_VERSION BRW_STR(BRW_VER_MAJOR) "." BRW_STR(BRW_VER_MINOR)
#endif
