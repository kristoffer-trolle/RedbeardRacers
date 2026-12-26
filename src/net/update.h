/* The game's own update: the first thing at every start (before the language menu) it asks GitHub for the update list; a higher version
 * than this one is fetched and put in place. No network, no answer within a few seconds, any button: the game just starts. */
#ifndef BRW_UPDATE_H
#define BRW_UPDATE_H
void update_run(const char *argv0); /* the screen (may end the program: a new version was put in place) */
void update_end(void);              /* before the loading: an abandoned check gives its memory back */
/* Android (platform_android.c): hands the APK to the system's installer; 1 = asked, then *_state: 0 waiting, 1 done, < 0 refused / failed */
int plat_apk_install(const char *apk);
int plat_apk_state(void);
#endif
