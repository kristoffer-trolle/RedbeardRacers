/* The game added to Steam as a non-Steam game has no pictures there: this puts ours (in the exe, win/steam.rc) into Steam's folder for
 * such pictures, userdata/<user>/config/grid/<id>*. Only for a shortcut the player has made to this game himself, only where there is
 * no picture yet (his own choice stays), and nothing else of Steam's is touched. Steam shows them after its next start. */
#include "steam_pc.h"
#include "platform.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

u32 steam_crc(const char *s, u32 c) { /* (crc32, go on from c) */
    for (c = ~c; *s; s++) {
        c ^= (u8)*s;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
static int has(const char *s, const char *what) { /* (upper and lower case the same) */
    size_t n = strlen(what);
    for (; *s; s++) if (!_strnicmp(s, what, n)) return 1;
    return 0;
}
/* shortcuts.vdf, Steam's binary key/values: 0 = a list begins (name), 1 = a text, 2 = a number, 8 = the list ends */
int steam_shortcuts(const u8 *d, int n, u32 *ids, int max) {
    int depth = 0, found = 0;
    u32 id = 0;
    const char *exe = "", *name = "";
    for (int i = 0; i < n;) {
        int type = d[i++];
        if (type == 8) {
            if (depth == 2 && (has(exe, "Redbeard Racers.exe") || has(exe, "\\brw.exe")) && found < max) /* (older ones have no number: made from the texts) */
                ids[found++] = id ? id : steam_crc(name, steam_crc(exe, 0)) | 0x80000000u;
            depth--;
            continue;
        }
        const char *key = (const char *)d + i;
        while (i < n && d[i]) i++;
        if (i++ >= n) break;
        if (type == 0) { if (++depth == 2) id = 0, exe = name = ""; }
        else if (type == 1) {
            const char *v = (const char *)d + i;
            while (i < n && d[i]) i++;
            if (i++ >= n) break;
            if (depth == 2 && !_stricmp(key, "exe")) exe = v;
            if (depth == 2 && !_stricmp(key, "appname")) name = v;
        } else if (type == 2) {
            if (i + 4 > n) break;
            if (depth == 2 && !_stricmp(key, "appid")) id = d[i] | (u32)d[i + 1] << 8 | (u32)d[i + 2] << 16 | (u32)d[i + 3] << 24;
            i += 4;
        } else break; /* (something new: leave it alone) */
    }
    return found;
}

static int there(const wchar_t *base) {
    static const wchar_t *ext[] = {L".png", L".jpg", L".jpeg", L".webp"};
    wchar_t p[1024];
    for (int k = 0; k < 4; k++) {
        swprintf(p, 1024, L"%ls%ls", base, ext[k]);
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return 1;
    }
    return 0;
}
static void put(const wchar_t *base, const char *res, const wchar_t *ext) {
    HRSRC r = FindResourceA(NULL, res, (LPCSTR)RT_RCDATA);
    HGLOBAL g = r ? LoadResource(NULL, r) : NULL;
    const void *data = g ? LockResource(g) : NULL;
    wchar_t p[1024];
    if (!data || there(base)) return;
    swprintf(p, 1024, L"%ls%ls", base, ext);
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = SizeofResource(NULL, r), got = 0;
    int ok = WriteFile(f, data, n, &got, NULL) && got == n;
    CloseHandle(f);
    if (!ok) DeleteFileW(p);
    LOG("steam: picture %s %s", res, ok ? "added" : "could not be written");
}

void steam_pictures(void) {
    wchar_t root[512] = L"", p[1024];
    DWORD len = sizeof root;
    const char *t = plat_getenv("BRW_STEAM_DIR"); /* test: another folder than Steam's */
    if (t) MultiByteToWideChar(CP_UTF8, 0, t, -1, root, 512);
    else if (plat_getenv("BRW_SHOT") || RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, NULL, root, &len) != ERROR_SUCCESS) return;
    WIN32_FIND_DATAW fd;
    swprintf(p, 1024, L"%ls/userdata/*", root);
    HANDLE h = FindFirstFileW(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        swprintf(p, 1024, L"%ls/userdata/%ls/config/shortcuts.vdf", root, fd.cFileName);
        FILE *f = _wfopen(p, L"rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        u8 *d = n > 0 && n < 4 << 20 ? malloc((size_t)n) : NULL;
        rewind(f);
        u32 ids[8];
        int k = d && fread(d, 1, (size_t)n, f) == (size_t)n ? steam_shortcuts(d, (int)n, ids, 8) : 0;
        fclose(f);
        free(d);
        if (!k) continue;
        swprintf(p, 1024, L"%ls/userdata/%ls/config/grid", root, fd.cFileName);
        CreateDirectoryW(p, NULL);
        while (k-- > 0) {
            static const struct { const wchar_t *suffix, *ext; const char *res; } pic[] = {
                {L"p", L".jpg", "STEAM_TALL"}, {L"", L".jpg", "STEAM_WIDE"}, {L"_hero", L".jpg", "STEAM_HERO"}, {L"_logo", L".png", "STEAM_LOGO"}};
            for (int q = 0; q < 4; q++) {
                swprintf(p, 1024, L"%ls/userdata/%ls/config/grid/%u%ls", root, fd.cFileName, ids[k], pic[q].suffix);
                put(p, pic[q].res, pic[q].ext);
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
