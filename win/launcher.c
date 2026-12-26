/* "Redbeard Racers.exe": starts the game (brw.exe, which finds its data itself) and passes the arguments on (-skipToGame ...).
 * In the project folder: build-dev/brw.exe (the local dev build), else build/brw.exe. In a release: game/brw.exe - and the first time
 * it makes the data from the player's own disc in disc/ (setup/, see tools/setup.py). */
#include <windows.h>
#include <stdio.h>

static char g_dir[MAX_PATH];

static int exists(const char *rel) {
    char p[MAX_PATH * 2];
    snprintf(p, sizeof p, "%s\\%s", g_dir, rel);
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}
/* the exit code, or -1 if it did not start */
static int run(char *cmd, const char *wd, DWORD flags, int wait) {
    STARTUPINFOA si = {sizeof si};
    PROCESS_INFORMATION pi;
    DWORD code = 0;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, flags, NULL, wd, &si, &pi)) return -1;
    if (wait) WaitForSingleObject(pi.hProcess, INFINITE), GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    return (int)code;
}
/* a release's first start: 1 = the data is there */
static int first_start(void) {
    char cmd[MAX_PATH * 4];
    if (exists("game\\data\\pack.bin")) return 1;
    snprintf(cmd, sizeof cmd, "\"%s\\setup\\python\\python.exe\" \"%s\\setup\\tools\\setup.py\" \"%s\"", g_dir, g_dir, g_dir);
    int r = run(cmd, g_dir, GetEnvironmentVariableA("BRW_SHOT", NULL, 0) ? CREATE_NO_WINDOW : CREATE_NEW_CONSOLE, 1); /* (tests: nothing pops up) */
    if (r == 0) return 1;
    if (r == 2)
        MessageBoxA(NULL, "Copy your own LEGO Racers (PC, 1999) into the \"disc\" folder first:\n\n"
                          "- the disc image: LEGO Racers.iso\n- or the two files data1.cab and data1.hdr from the CD\n\n"
                          "Then start Redbeard Racers again.", "Redbeard Racers", MB_ICONINFORMATION);
    else
        MessageBoxA(NULL, "The game's data could not be made from the files in the \"disc\" folder.\n\n"
                          "Is it the right version (see README)? Is there 1 GB of free disk space?\nDetails: setup\\log.txt",
                    "Redbeard Racers", MB_ICONERROR);
    return 0;
}

int WINAPI WinMain(HINSTANCE h, HINSTANCE prev, LPSTR args, int show) {
    char exe[MAX_PATH * 2], wd[MAX_PATH * 2], cmd[MAX_PATH * 4];
    GetModuleFileNameA(NULL, g_dir, MAX_PATH);
    char *s = strrchr(g_dir, '\\');
    if (s) *s = 0;
    static const char *k_try[] = {"build-dev", "build", "game"};
    for (int i = 0; i < 3; i++) {
        snprintf(exe, sizeof exe, "%s\\brw.exe", k_try[i]);
        if (!exists(exe)) continue;
        if (i == 2 && !first_start()) return 1;
        snprintf(wd, sizeof wd, "%s\\%s", g_dir, k_try[i]);
        snprintf(cmd, sizeof cmd, "\"%s\\brw.exe\" %s", wd, args ? args : "");
        if (run(cmd, wd, 0, 0) == 0) return 0;
    }
    MessageBoxA(NULL, "brw.exe was not found (build-dev\\, build\\ or game\\).", "Redbeard Racers", MB_ICONERROR);
    return 1;
}
