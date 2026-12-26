/* Android TV: the game makes its data itself (included by platform_android.c, which owns the window and the input).
 * The player puts the two files data1.cab + data1.hdr from their own LEGO Racers disc (or the disc image, .iso) in a folder
 * "RedbeardRacers" on a USB stick. On a start without data this screen asks for read access to the stick
 * (READ_EXTERNAL_STORAGE: the app targets API 29 with requestLegacyExternalStorage, so plain file paths work on Android 11+
 * too), finds the folder on any volume, and makes the data with a progress bar:
 *   - the ripper (src/rip/rip.c, the same output as tools/ripper/rip.py) -> files/rip/ (its music -> files/music/)
 *   - our own data from the APK (assets/own/: songs, radio, voices, sound effects, the loading pictures, the languages)
 *     -> files/own/ (music/, radio/, load/ -> files/ itself: read loose while playing)
 *   - rip/ + own/ packed into files/pack.bin (as tools/make_pack.py, with assets/used_files.txt)
 * own.txt remembers which APK's own data the pack holds: a new APK repacks without the stick (rip/ is kept); a new ripper
 * (RIP_VERSION) needs the stick again.
 * The texts are in the code (Danish / English): the language files are in the data that is not there yet. */
#include <android/asset_manager.h>
#include <dirent.h>
#include <errno.h>
#include <jni.h>
#include <sys/system_properties.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <strings.h>

#define IMP_DIR "RedbeardRacers"
#define RIP_VERSION "1" /* (raise when src/rip/rip.c makes other data: the stick is needed again) */
#include "../rip/rip.h"

/* ---- the read permission (JNI on the NativeActivity object) ---- */
static JNIEnv *jni_env(void) {
    static JNIEnv *env;
    if (!env) (*g_app->activity->vm)->AttachCurrentThread(g_app->activity->vm, &env, NULL);
    return env;
}
static int perm_granted(int ask) {
    JNIEnv *env = jni_env();
    if (!env) return 0;
    jobject act = g_app->activity->clazz;
    jclass cls = (*env)->GetObjectClass(env, act);
    jstring p = (*env)->NewStringUTF(env, "android.permission.READ_EXTERNAL_STORAGE");
    jmethodID chk = (*env)->GetMethodID(env, cls, "checkSelfPermission", "(Ljava/lang/String;)I");
    int ok = chk && (*env)->CallIntMethod(env, act, chk, p) == 0; /* (PackageManager.PERMISSION_GRANTED) */
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), ok = 0;
    if (!ok && ask) {
        jclass scls = (*env)->FindClass(env, "java/lang/String");
        jobjectArray arr = (*env)->NewObjectArray(env, 1, scls, p);
        jmethodID req = (*env)->GetMethodID(env, cls, "requestPermissions", "([Ljava/lang/String;I)V");
        if (req) (*env)->CallVoidMethod(env, act, req, arr, 1);
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, arr);
        (*env)->DeleteLocalRef(env, scls);
    }
    (*env)->DeleteLocalRef(env, p);
    (*env)->DeleteLocalRef(env, cls);
    return ok;
}

/* ---- where the folder is ---- */
static int file_stat(const char *path, long long *size, long long *mtime) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return 0;
    if (size) *size = st.st_size;
    if (mtime) *mtime = st.st_mtime;
    return 1;
}
/* every storage volume Android knows (StorageManager.getStorageVolumes: the USB stick with its real path, whatever it is
 * called - a listing of /storage does not always show it); n paths, 0 = none */
static int vol_paths(char out[][200], int max) {
    JNIEnv *env = jni_env();
    if (!env) return 0;
    int n = 0;
    char sdk_s[PROP_VALUE_MAX] = "0";
    __system_property_get("ro.build.version.sdk", sdk_s);
    int sdk = atoi(sdk_s);
    jobject act = g_app->activity->clazz;
    jclass ccls = (*env)->GetObjectClass(env, act);
    jmethodID gss = (*env)->GetMethodID(env, ccls, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    jstring name = (*env)->NewStringUTF(env, "storage");
    jobject sm = gss ? (*env)->CallObjectMethod(env, act, gss, name) : NULL;
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), sm = NULL;
    if (sm) {
        jclass smc = (*env)->GetObjectClass(env, sm);
        jmethodID gv = (*env)->GetMethodID(env, smc, "getStorageVolumes", "()Ljava/util/List;");
        jobject list = gv ? (*env)->CallObjectMethod(env, sm, gv) : NULL;
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), list = NULL;
        if (list) {
            jclass lc = (*env)->GetObjectClass(env, list);
            jmethodID size = (*env)->GetMethodID(env, lc, "size", "()I"), get = (*env)->GetMethodID(env, lc, "get", "(I)Ljava/lang/Object;");
            int cnt = (*env)->CallIntMethod(env, list, size);
            for (int i = 0; i < cnt && n < max; i++) {
                jobject v = (*env)->CallObjectMethod(env, list, get, i);
                if (!v) continue;
                jclass vc = (*env)->GetObjectClass(env, v);
                jstring path = NULL;
                if (sdk >= 30) { /* (StorageVolume.getDirectory: a File, NULL when not mounted) */
                    jmethodID gd = (*env)->GetMethodID(env, vc, "getDirectory", "()Ljava/io/File;");
                    jobject f = gd ? (*env)->CallObjectMethod(env, v, gd) : NULL;
                    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), f = NULL;
                    if (f) {
                        jclass fc = (*env)->GetObjectClass(env, f);
                        jmethodID ap = (*env)->GetMethodID(env, fc, "getAbsolutePath", "()Ljava/lang/String;");
                        path = (jstring)(*env)->CallObjectMethod(env, f, ap);
                        (*env)->DeleteLocalRef(env, fc);
                        (*env)->DeleteLocalRef(env, f);
                    }
                } else { /* (before Android 11: getPath) */
                    jmethodID gp = (*env)->GetMethodID(env, vc, "getPath", "()Ljava/lang/String;");
                    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), gp = NULL;
                    path = gp ? (jstring)(*env)->CallObjectMethod(env, v, gp) : NULL;
                }
                if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), path = NULL;
                if (path) {
                    const char *c = (*env)->GetStringUTFChars(env, path, NULL);
                    if (c) snprintf(out[n++], 200, "%s", c), (*env)->ReleaseStringUTFChars(env, path, c);
                    (*env)->DeleteLocalRef(env, path);
                }
                (*env)->DeleteLocalRef(env, vc);
                (*env)->DeleteLocalRef(env, v);
            }
            (*env)->DeleteLocalRef(env, lc);
            (*env)->DeleteLocalRef(env, list);
        }
        (*env)->DeleteLocalRef(env, smc);
        (*env)->DeleteLocalRef(env, sm);
    }
    (*env)->DeleteLocalRef(env, name);
    (*env)->DeleteLocalRef(env, ccls);
    return n;
}

/* the app's own folders on every volume (Context.getExternalFilesDirs: <volume>/Android/data/<package>/files) - readable
 * without any permission, and they give each volume's path; n paths */
static int own_dirs(char out[][200], int max) {
    JNIEnv *env = jni_env();
    if (!env) return 0;
    int n = 0;
    jobject act = g_app->activity->clazz;
    jclass c = (*env)->GetObjectClass(env, act);
    jmethodID m = (*env)->GetMethodID(env, c, "getExternalFilesDirs", "(Ljava/lang/String;)[Ljava/io/File;");
    jobjectArray arr = m ? (jobjectArray)(*env)->CallObjectMethod(env, act, m, NULL) : NULL;
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env), arr = NULL;
    if (arr) {
        int cnt = (*env)->GetArrayLength(env, arr);
        for (int i = 0; i < cnt && n < max; i++) {
            jobject f = (*env)->GetObjectArrayElement(env, arr, i);
            if (!f) continue;
            jclass fc = (*env)->GetObjectClass(env, f);
            jmethodID ap = (*env)->GetMethodID(env, fc, "getAbsolutePath", "()Ljava/lang/String;");
            jstring js = (jstring)(*env)->CallObjectMethod(env, f, ap);
            if (js) {
                const char *s = (*env)->GetStringUTFChars(env, js, NULL);
                if (s) snprintf(out[n++], 200, "%s", s), (*env)->ReleaseStringUTFChars(env, js, s);
                (*env)->DeleteLocalRef(env, js);
            }
            (*env)->DeleteLocalRef(env, fc);
            (*env)->DeleteLocalRef(env, f);
        }
        (*env)->DeleteLocalRef(env, arr);
    }
    (*env)->DeleteLocalRef(env, c);
    return n;
}

/* what the search saw (shown small at the bottom of the screen, and logged when it changes): the volumes and why each failed */
static char g_imp_diag[400];
static void diag_add(const char *vol, const char *what) {
    size_t l = strlen(g_imp_diag);
    const char *b = strrchr(vol, '/');
    snprintf(g_imp_diag + l, sizeof g_imp_diag - l, "%s%s: %s", l ? "  " : "", b && b[1] ? b + 1 : vol, what);
}
static int ends_ci(const char *s, const char *e) {
    size_t a = strlen(s), b = strlen(e);
    return a >= b && !strcasecmp(s + a - b, e);
}
/* one place: <vol>/RedbeardRacers with data1.cab + data1.hdr (any case), or a .iso in it -> out = what rip_disc takes */
static int imp_try(const char *vol, char *out, int n) {
    char p[700];
    snprintf(p, sizeof p, "%s/" IMP_DIR, vol);
    DIR *d = opendir(p);
    if (!d) {
        int e = errno;
        struct stat st;
        if (stat(vol, &st)) diag_add(vol, errno == EACCES ? "access denied" : "not there");
        else diag_add(vol, e == EACCES ? "access denied" : "no RedbeardRacers folder");
        return 0;
    }
    int cab = 0, hdr = 0;
    char iso[300] = "";
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcasecmp(e->d_name, "data1.cab")) cab = 1;
        if (!strcasecmp(e->d_name, "data1.hdr")) hdr = 1;
        if (ends_ci(e->d_name, ".iso")) snprintf(iso, sizeof iso, "%s", e->d_name);
    }
    closedir(d);
    if (cab && hdr) {
        snprintf(out, n, "%s", p);
        return 1;
    }
    if (iso[0]) {
        snprintf(out, n, "%s/%s", p, iso);
        return 1;
    }
    diag_add(vol, "no data1.cab + data1.hdr in the folder");
    return 0;
}
/* the stick's folder (out), 1 = found: Android's volumes, the folders under /storage and /mnt/media_rw, the box's own storage */
static char vols[16][200]; /* (the last search's places: the folder browser's first list) */
static int g_nvols;
static int imp_find(char *out, int n) {
    char sdk_s[PROP_VALUE_MAX] = "?", rel[PROP_VALUE_MAX] = "?";
    __system_property_get("ro.build.version.sdk", sdk_s);
    __system_property_get("ro.build.version.release", rel);
    snprintf(g_imp_diag, sizeof g_imp_diag, "Android %s (%s)", rel, sdk_s);
    int nv = 0;
    { /* (first the volumes the app's own folders are on: <vol>/Android/data/<package>/files) */
        static char own[6][200];
        int no = own_dirs(own, 6);
        for (int i = 0; i < no && nv < 14; i++) {
            if (!strcmp(own[i], g_android_files)) continue;
            snprintf(vols[nv++], 200, "%s", own[i]);
            char *a = strstr(own[i], "/Android/data/");
            if (a) *a = 0, snprintf(vols[nv++], 200, "%s", own[i]);
        }
    }
    nv += vol_paths(vols + nv, 14 - nv);
    static const char *k_roots[] = {"/storage", "/mnt/media_rw", "/mnt/usb", "/mnt/usb_storage"};
    for (int r = 0; r < 4 && nv < 16; r++) {
        DIR *d = opendir(k_roots[r]);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d)) && nv < 16) {
            if (e->d_name[0] == '.' || !strcmp(e->d_name, "emulated") || !strcmp(e->d_name, "self")) continue;
            char p[200];
            snprintf(p, sizeof p, "%s/%s", k_roots[r], e->d_name);
            int dup = 0;
            for (int i = 0; i < nv; i++) dup |= !strcmp(vols[i], p);
            if (!dup) snprintf(vols[nv++], 200, "%s", p);
        }
        closedir(d);
    }
    if (nv < 16) snprintf(vols[nv++], 200, "/sdcard");
    if (nv < 16) snprintf(vols[nv++], 200, "/sdcard/Download");
    g_nvols = nv;
    for (int i = 0; i < nv; i++)
        if (imp_try(vols[i], out, n)) return 1;
    static char last[400];
    if (strcmp(last, g_imp_diag)) {
        snprintf(last, sizeof last, "%s", g_imp_diag);
        LOG("import: %s", g_imp_diag);
    }
    return 0;
}

static void mkdirs_for(const char *path) { /* the folders above a file */
    char p[800];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0775);
            *s = '/';
        }
}

/* ---- small files: a line in, a line out ---- */
static void read_line(const char *name, char *out, int n) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", g_android_data, name);
    out[0] = 0;
    FILE *f = fopen(p, "rb");
    if (!f) return;
    if (!fgets(out, n, f)) out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
}
static int write_line(const char *name, const char *s) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", g_android_data, name);
    mkdirs_for(p);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    fprintf(f, "%s\n", s);
    return fclose(f) == 0;
}
static void rm_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[900];
        snprintf(p, sizeof p, "%s/%s", path, e->d_name);
        struct stat st;
        if (!lstat(p, &st) && S_ISDIR(st.st_mode)) rm_tree(p);
        else unlink(p);
    }
    closedir(d);
    rmdir(path);
}

/* ---- the APK's own data (assets/own/, listed in own_files.txt) ---- */
static char *asset_text(const char *name) { /* malloc'ed, NUL-terminated; NULL = not there */
    AAsset *a = AAssetManager_open(g_app->activity->assetManager, name, AASSET_MODE_BUFFER);
    if (!a) return NULL;
    off_t n = AAsset_getLength(a);
    char *t = malloc((size_t)n + 1);
    if (t && AAsset_read(a, t, (size_t)n) != n) free(t), t = NULL;
    if (t) t[n] = 0;
    AAsset_close(a);
    return t;
}

/* ---- the screen ---- */
enum { IS_PERM, IS_FIND, IS_MAKE, IS_DONE, IS_FAIL, IS_BROWSE };

/* ---- the folder browser (when the search does not find the stick: the player finds the folder; Google TV has no
 * folder picker of its own). A list: the places, then folders, data1.cab folders and .iso files; OK opens, BACK goes up. */
#define BR_MAX 256
static char g_br_dir[600];            /* "" = the list of places */
static char g_br_name[BR_MAX][64];
static u8 g_br_kind[BR_MAX];          /* 0 folder, 1 .iso, 2 "use this folder", 3 a place (full path) */
static int g_br_n, g_br_sel, g_br_top;
static int br_cmp(const void *a, const void *b) { return strcasecmp((const char *)a, (const char *)b); }
static void br_open(const char *dir) {
    snprintf(g_br_dir, sizeof g_br_dir, "%s", dir);
    g_br_n = g_br_sel = g_br_top = 0;
    if (!dir[0]) {
        for (int i = 0; i < g_nvols && g_br_n < BR_MAX; i++) {
            if (access(vols[i], R_OK | X_OK)) continue;
            snprintf(g_br_name[g_br_n], 64, "%s", vols[i]);
            g_br_kind[g_br_n++] = 3;
        }
        return;
    }
    DIR *d = opendir(dir);
    if (!d) return;
    int cab = 0, hdr = 0, nd = 0;
    static char dirs[BR_MAX][64], isos[BR_MAX][64];
    int ni = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || strlen(e->d_name) >= 64) continue;
        if (!strcasecmp(e->d_name, "data1.cab")) cab = 1;
        if (!strcasecmp(e->d_name, "data1.hdr")) hdr = 1;
        char p[700];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode) && nd < BR_MAX) snprintf(dirs[nd++], 64, "%s", e->d_name);
        else if (ends_ci(e->d_name, ".iso") && ni < BR_MAX) snprintf(isos[ni++], 64, "%s", e->d_name);
    }
    closedir(d);
    qsort(dirs, (size_t)nd, 64, br_cmp);
    qsort(isos, (size_t)ni, 64, br_cmp);
    if (cab && hdr) snprintf(g_br_name[g_br_n], 64, "data1.cab + data1.hdr"), g_br_kind[g_br_n++] = 2;
    for (int i = 0; i < ni && g_br_n < BR_MAX; i++) snprintf(g_br_name[g_br_n], 64, "%s", isos[i]), g_br_kind[g_br_n++] = 1;
    for (int i = 0; i < nd && g_br_n < BR_MAX; i++) snprintf(g_br_name[g_br_n], 64, "%s", dirs[i]), g_br_kind[g_br_n++] = 0;
}
static void br_up(void) { /* BACK: one folder up; from a place's own folder back to the places */
    for (int i = 0; i < g_nvols; i++)
        if (!strcmp(g_br_dir, vols[i])) {
            br_open("");
            return;
        }
    char *sl = strrchr(g_br_dir, '/');
    if (!sl || sl == g_br_dir) {
        br_open("");
        return;
    }
    char up[600];
    snprintf(up, sizeof up, "%.*s", (int)(sl - g_br_dir), g_br_dir);
    br_open(up);
}
static void br_draw(f32 u, f32 s, int da) {
    f32 ts = s * 0.7f, lh = 44 * u, y0 = 300 * u;
    const char *where = g_br_dir[0] ? g_br_dir : (da ? "Find mappen med data1.cab og data1.hdr (eller en .iso):" : "Find the folder with data1.cab and data1.hdr (or an .iso):");
    font_draw_shadow(where, 120 * u, 220 * u, ts, 0xb4bed2ff);
    const int rows = 7;
    if (g_br_sel < g_br_top) g_br_top = g_br_sel;
    if (g_br_sel >= g_br_top + rows) g_br_top = g_br_sel - rows + 1;
    if (!g_br_n) font_draw_shadow(da ? "(tom)" : "(empty)", 160 * u, y0, ts, 0x8090a0ff);
    for (int i = g_br_top; i < g_br_n && i < g_br_top + rows; i++) {
        f32 y = y0 + (f32)(i - g_br_top) * lh;
        if (i == g_br_sel) r_quad2d(110 * u, y - 8 * u, g_w - 220 * u, lh, 0, 0, 0, 1, 1, 0x304878ff);
        char line[120];
        int k = g_br_kind[i];
        if (k == 2) snprintf(line, sizeof line, "%s  %s", da ? "> BRUG DENNE MAPPE:" : "> USE THIS FOLDER:", g_br_name[i]);
        else if (k == 1) snprintf(line, sizeof line, "%s %s", da ? "> BRUG DISKEN:" : "> USE THE DISC:", g_br_name[i]);
        else snprintf(line, sizeof line, "%s%s", g_br_name[i], k == 0 ? "/" : ""); /* (the font has no brackets) */
        font_draw_shadow(line, 140 * u, y, ts, k == 2 || k == 1 ? 0x80ff80ff : 0xffffffff);
    }
}
static char g_imp_step[64];
static int g_imp_again; /* a new version packs its data again: no stick, and the screen says so */
static void imp_draw(int state, f32 frac, const char *err) {
    int da = !strcmp(g_plat_lang, "da");
    int w = g_w, h = g_h;
    f32 u = h / 720.0f, s = 3.0f * u;
    r_begin_2d(w, h);
    r_quad2d(0, 0, (f32)w, (f32)h, 0, 0, 0, 1, 1, 0x101830ff);
    const char *title = da ? "REDBEARD RACERS - SPILDATA" : "REDBEARD RACERS - GAME DATA";
    font_draw_shadow(title, (w - font_width(title, s * 1.4f)) * 0.5f, 120 * u, s * 1.4f, 0xffd040ff);
    const char *l1 = "", *l2 = "", *l3 = "";
    char buf[96];
    switch (state) {
    case IS_PERM:
        l1 = da ? "Spillet skal have lov til at læse USB-stikket." : "The game needs permission to read the USB stick.";
        l2 = da ? "Vælg TILLAD i vinduet." : "Choose ALLOW in the window.";
        l3 = da ? "OK / A: spørg igen      BACK: afslut" : "OK / A: ask again      BACK: quit";
        break;
    case IS_FIND:
        l1 = da ? "Sæt USB-stikket i TV-boksen. På stikket: mappen RedbeardRacers" : "Put the USB stick in the TV box. On it: the folder RedbeardRacers";
        l2 = da ? "med data1.cab og data1.hdr fra din egen LEGO Racers-disk." : "with data1.cab and data1.hdr from your own LEGO Racers disc.";
        l3 = da ? "OK / A: find mappen selv      BACK: afslut" : "OK / A: find the folder yourself      BACK: quit";
        break;
    case IS_BROWSE:
        l3 = da ? "OK / A: åbn      BACK: tilbage" : "OK / A: open      BACK: back";
        break;
    case IS_MAKE:
        if (g_imp_again) snprintf(buf, sizeof buf, da ? "Gør den nye version klar ... %d %%" : "Getting the new version ready ... %d %%", (int)(frac * 100));
        else snprintf(buf, sizeof buf, da ? "Laver spildata ... %d %%" : "Making the game data ... %d %%", (int)(frac * 100));
        l1 = buf;
        if (g_imp_again) l2 = da ? "USB-stikket skal ikke bruges." : "The USB stick is not needed.";
        else l2 = da ? "Tag ikke USB-stikket ud." : "Do not take out the USB stick.";
        break;
    case IS_DONE:
        l1 = da ? "Færdig! Spillet starter." : "Done! The game starts.";
        l2 = da ? "Du kan tage USB-stikket ud og sætte controlleren i." : "You can take out the USB stick and plug in the controller.";
        break;
    case IS_FAIL:
        l1 = da ? "Det gik galt:" : "It failed:";
        l2 = err;
        l3 = da ? "OK / A: prøv igen      BACK: afslut" : "OK / A: try again      BACK: quit";
        break;
    }
    f32 ts = s * 0.8f;
    if (state == IS_BROWSE) {
        br_draw(u, s, da);
        font_draw_shadow(l3, (w - font_width(l3, ts)) * 0.5f, 640 * u, ts, 0xb4bed2ff);
        r_end_2d();
        if (g_surf != EGL_NO_SURFACE) eglSwapBuffers(g_dpy, g_surf);
        return;
    }
    font_draw_shadow(l1, (w - font_width(l1, ts)) * 0.5f, 300 * u, ts, 0xffffffff);
    font_draw_shadow(l2, (w - font_width(l2, ts)) * 0.5f, 350 * u, ts, 0xb4bed2ff);
    if (state == IS_MAKE || state == IS_DONE) {
        f32 bw = 800 * u, bx = (w - bw) * 0.5f, by = 430 * u;
        r_quad2d(bx - 4 * u, by - 4 * u, bw + 8 * u, 40 * u, 0, 0, 0, 1, 1, 0x000000ff);
        r_quad2d(bx, by, bw * CLAMP(frac, 0.0f, 1.0f), 32 * u, 0, 0, 0, 1, 1, 0x40c040ff);
    }
    font_draw_shadow(l3, (w - font_width(l3, ts)) * 0.5f, 600 * u, ts, 0xb4bed2ff);
    if (state == IS_FIND && g_imp_diag[0]) { /* (what the search saw: to read out when the stick is not found) */
        f32 ds = 1.5f * u;
        font_draw_shadow(g_imp_diag, (w - font_width(g_imp_diag, ds)) * 0.5f, 680 * u, ds, 0x8090a0ff);
    }
    r_end_2d();
    if (g_surf != EGL_NO_SURFACE) eglSwapBuffers(g_dpy, g_surf);
}

static void imp_quit(void) { /* BACK on the screen: the app ends (the game cannot start without the data) */
    ANativeActivity_finish(g_app->activity);
    while (!g_app->destroyRequested) pump(1);
    exit(0);
}

/* the progress bar over the steps: [f0, f1) of the whole is this step */
static f32 g_prog0, g_prog1;
static double g_prog_last;
static void imp_progress(const char *step, float f) {
    pump(0);
    if (g_quit) imp_quit();
    double now = plat_time();
    if (now - g_prog_last < 1.0 / 20) return;
    g_prog_last = now;
    if (strcmp(step, g_imp_step)) snprintf(g_imp_step, sizeof g_imp_step, "%s", step), LOG("import: %s", step);
    imp_draw(IS_MAKE, g_prog0 + (g_prog1 - g_prog0) * CLAMP(f, 0.0f, 1.0f), "");
}
static void prog_span(f32 a, f32 b) {
    g_prog0 = a, g_prog1 = b;
    imp_progress("", 0);
}

/* our own data from the APK: music/, radio/, load/ -> files/, the rest -> files/own/; 1 = done */
static int own_extract(char *err, int errn) {
    char *list = asset_text("own_files.txt");
    if (!list) {
        snprintf(err, errn, "the APK has no own_files.txt");
        return 0;
    }
    char p[800];
    snprintf(p, sizeof p, "%s/own", g_android_data);
    rm_tree(p);
    int total = 0, done = 0;
    for (char *c = list; *c; c++) total += *c == '\n';
    static u8 buf[1 << 18];
    for (char *line = list; *line;) {
        char *e = strchr(line, '\n');
        if (e) *e = 0;
        line[strcspn(line, "\r")] = 0;
        if (line[0]) {
            int loose = !strncmp(line, "music/", 6) || !strncmp(line, "radio/", 6) || !strncmp(line, "load/", 5);
            char an[600];
            snprintf(an, sizeof an, "own/%s", line);
            snprintf(p, sizeof p, "%s/%s%s", g_android_data, loose ? "" : "own/", line);
            mkdirs_for(p);
            unlink(p); /* (an old file from an earlier copy: written anew) */
            AAsset *a = AAssetManager_open(g_app->activity->assetManager, an, AASSET_MODE_STREAMING);
            FILE *f = a ? fopen(p, "wb") : NULL;
            if (!a || !f) {
                int en = errno;
                if (a) AAsset_close(a);
                char dir[800];
                snprintf(dir, sizeof dir, "%s", p);
                char *sl = strrchr(dir, '/');
                if (sl) *sl = 0;
                struct stat st;
                int sr = stat(dir, &st);
                LOG("import: cannot write %s (%s); the folder: stat %d uid %d mode %o, the app uid %d", p, strerror(en), sr,
                    sr ? -1 : (int)st.st_uid, sr ? 0 : (unsigned)st.st_mode, (int)getuid());
                errno = en;
                snprintf(err, errn, "%s (%s)", line, a ? strerror(errno) : "not in the APK");
                free(list);
                return 0;
            }
            int k, bad = 0;
            while ((k = AAsset_read(a, buf, sizeof buf)) > 0)
                if (fwrite(buf, 1, (size_t)k, f) != (size_t)k) bad = 1;
            AAsset_close(a);
            if (fclose(f) || bad || k < 0) {
                snprintf(err, errn, "%s (%s)", line, strerror(errno ? errno : EIO));
                free(list);
                return 0;
            }
            imp_progress("own data", (float)++done / (float)(total ? total : 1));
        }
        if (!e) break;
        line = e + 1;
    }
    free(list);
    return 1;
}
/* rip/ + own/ -> pack.bin, and own.txt = this APK's stamp; 1 = done */
static int imp_pack(char *err, int errn) {
    char *used = asset_text("used_files.txt"), *stamp = asset_text("own_stamp.txt");
    char rip[600], own[600];
    snprintf(rip, sizeof rip, "%s/rip", g_android_data);
    snprintf(own, sizeof own, "%s/own", g_android_data);
    const char *roots[2] = {rip, own};
    int ok = !rip_pack(roots, 2, used, g_android_data, imp_progress, err, errn);
    if (ok) {
        if (stamp) stamp[strcspn(stamp, "\r\n")] = 0;
        ok = write_line("own.txt", stamp ? stamp : "?");
        if (!ok) snprintf(err, errn, "own.txt (%s)", strerror(errno));
    }
    free(used), free(stamp);
    return ok;
}
/* moves the ripped music (rip/music/x.bra) to files/music/ (read loose while playing) */
static void move_music(void) {
    char src[700], dst[700];
    snprintf(src, sizeof src, "%s/rip/music", g_android_data);
    DIR *d = opendir(src);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char a[900], b[900];
        snprintf(a, sizeof a, "%s/%s", src, e->d_name);
        snprintf(dst, sizeof dst, "%s/music/%s", g_android_data, e->d_name);
        snprintf(b, sizeof b, "%s", dst);
        mkdirs_for(b);
        unlink(b);
        rename(a, b);
    }
    closedir(d);
}
/* the whole job from the disc files in src; 1 = done */
static int imp_make(const char *src, char *err, int errn) {
    struct statvfs vs;
    if (!statvfs(g_android_data, &vs) && (long long)vs.f_bavail * (long long)vs.f_bsize < (300ll << 20)) {
        snprintf(err, errn, !strcmp(g_plat_lang, "da") ? "Ikke plads nok (300 MB skal bruges)" : "Not enough space (300 MB needed)");
        return 0;
    }
    char p[700];
    snprintf(p, sizeof p, "%s/pack.bin", g_android_data);
    unlink(p); /* (no pack.bin until all of it is made) */
    snprintf(p, sizeof p, "%s/rip", g_android_data);
    rm_tree(p);
    double t0 = plat_time();
    prog_span(0.0f, 0.55f);
    if (rip_disc(src, p, imp_progress, err, errn)) return 0;
    LOG("import: ripped in %.1f s", plat_time() - t0);
    prog_span(0.55f, 0.7f);
    rip_adpcm(p);
    move_music();
    prog_span(0.7f, 0.85f);
    if (!own_extract(err, errn)) return 0;
    prog_span(0.85f, 1.0f);
    if (!imp_pack(err, errn)) return 0;
    if (!write_line("rip_version.txt", RIP_VERSION)) {
        snprintf(err, errn, "rip_version.txt (%s)", strerror(errno));
        return 0;
    }
    LOG("import: the game data made from %s in %.1f s", src, plat_time() - t0);
    return 1;
}
/* a new APK (other own data), the disc's data still there: our files again + the pack; 1 = done */
static int imp_repack(char *err, int errn) {
    char p[700];
    snprintf(p, sizeof p, "%s/pack.bin", g_android_data);
    unlink(p);
    prog_span(0.0f, 0.5f);
    if (!own_extract(err, errn)) return 0;
    prog_span(0.5f, 1.0f);
    return imp_pack(err, errn);
}

/* before the data is read (plat_loading_start): the data there, or made now */
/* the data folder: files/ itself for data copied in by hand (own.txt = dev), else files/game - or game1, game2 ... when a
 * folder there is not the app's (left by an earlier install of the app: another user id, it cannot be written or moved) */
static void data_folder(void) {
    char p[600], dev[16];
    snprintf(g_android_data, sizeof g_android_data, "%s", g_android_files);
    read_line("own.txt", dev, sizeof dev);
    if (!strcmp(dev, "dev")) return;
    for (int i = 0; i < 20; i++) {
        snprintf(p, sizeof p, i ? "%s/game%d" : "%s/game", g_android_files, i);
        if (!access(p, F_OK) && access(p, W_OK | X_OK)) {
            LOG("import: %s is not the app's (an earlier install) - another folder", p);
            continue;
        }
        mkdir(p, 0775);
        snprintf(g_android_data, sizeof g_android_data, "%s", p);
        return;
    }
}
/* data from the first version, which kept it in files/ itself: not read any more (the save file, the logs and env.txt stay) */
static void old_data_remove(void) {
    static const char *const old[] = {"pack.bin", "pack.tmp", "import.txt", "loading.img", "loading_da.img", "loading_en.img", "loading_zh.img",
                                      "load", "music", "radio"};
    if (!strcmp(g_android_data, g_android_files)) return; /* (copied in by hand: this is the data) */
    for (int i = 0; i < (int)(sizeof old / sizeof old[0]); i++) {
        char p[700];
        snprintf(p, sizeof p, "%s/%s", g_android_files, old[i]);
        if (access(p, F_OK)) continue;
        rm_tree(p);
        LOG("import: old %s %s", old[i], access(p, F_OK) ? "removed" : "could not be removed");
    }
}
static void android_import(void) {
    if (g_test || getenv("BRW_DATA")) return;
    data_folder();
    old_data_remove();
    char have[700], ver[32], own_now[96], *stamp = asset_text("own_stamp.txt");
    snprintf(own_now, sizeof own_now, "%s", stamp ? stamp : "?");
    own_now[strcspn(own_now, "\r\n")] = 0;
    free(stamp);
    snprintf(have, sizeof have, "%s/pack.bin", g_android_data);
    int has_pack = file_stat(have, NULL, NULL);
    char own_was[96];
    read_line("own.txt", own_was, sizeof own_was);
    read_line("rip_version.txt", ver, sizeof ver);
    if (has_pack && !strcmp(own_was, "dev")) return; /* (data copied in by hand: tools/make_android.py --data - left alone) */
    if (has_pack && !strcmp(own_was, own_now) && !strcmp(ver, RIP_VERSION)) return;
    char err[200] = "";
    int state;
    if (!strcmp(ver, RIP_VERSION)) { /* (a new APK: our own data again, no stick needed) */
        LOG("import: new own data (%s -> %s) - packing again", own_was, own_now);
        g_imp_again = 1;
        imp_draw(IS_MAKE, 0, "");
        if (imp_repack(err, sizeof err)) return;
        g_imp_again = 0;
        LOG("import failed: %s", err);
        state = IS_FAIL;
    } else {
        LOG("import: no game data in %s - the USB stick screen", g_android_data);
        state = perm_granted(0) ? IS_FIND : IS_PERM;
        if (state == IS_PERM) perm_granted(1);
    }
    u8 prev_ok = 1, prev_back = 1, prev_up = 1, prev_dn = 1;
    double t_find = 0, t_rep = 0;
    char src[600];
    for (;;) {
        pump(0);
        if (g_quit) imp_quit();
        if (!g_resumed || g_surf == EGL_NO_SURFACE) {
            if (state == IS_PERM && perm_granted(0)) state = IS_FIND; /* (the permission window pauses the game) */
            pump(1);
            continue;
        }
        u8 ok = g_pb[PB_A] || g_key[AKEYCODE_DPAD_CENTER] || g_key[AKEYCODE_ENTER] || g_key[AKEYCODE_SPACE];
        u8 back = g_pb[PB_SELECT] || g_pb[PB_B] || g_key[AKEYCODE_BACK] || g_key[AKEYCODE_ESCAPE];
        u8 up = g_pb[PB_DU] || g_key[AKEYCODE_DPAD_UP], dn = g_pb[PB_DD] || g_key[AKEYCODE_DPAD_DOWN];
        int ok_p = ok && !prev_ok, back_p = back && !prev_back;
        double now = plat_time();
        int up_p = up && (!prev_up || now > t_rep), dn_p = dn && (!prev_dn || now > t_rep); /* (held: repeats) */
        if ((up && !prev_up) || (dn && !prev_dn)) t_rep = now + 0.4;
        else if (up_p || dn_p) t_rep = now + 0.08;
        prev_ok = ok, prev_back = back, prev_up = up, prev_dn = dn;
        src[0] = 0;
        if (state == IS_BROWSE) {
            if (back_p) {
                if (g_br_dir[0]) br_up();
                else state = IS_FIND, t_find = 0;
                back_p = 0;
            }
            if (up_p && g_br_sel > 0) g_br_sel--;
            if (dn_p && g_br_sel < g_br_n - 1) g_br_sel++;
            if (ok_p && g_br_sel < g_br_n) {
                int k = g_br_kind[g_br_sel];
                char p[700];
                if (k == 3) snprintf(p, sizeof p, "%s", g_br_name[g_br_sel]);
                else snprintf(p, sizeof p, "%s/%s", g_br_dir, g_br_name[g_br_sel]);
                if (k == 2) snprintf(src, sizeof src, "%s", g_br_dir);
                else if (k == 1) snprintf(src, sizeof src, "%s", p);
                else br_open(p);
            }
        }
        if (back_p) imp_quit();
        if (state == IS_FIND && ok_p) {
            if (!g_nvols) imp_find(src, sizeof src), src[0] = 0;
            br_open(""), state = IS_BROWSE;
        }
        if (state == IS_PERM) {
            if (perm_granted(0)) state = IS_FIND;
            else if (ok_p) perm_granted(1);
        }
        if (state == IS_FIND && now - t_find > 1.0) {
            t_find = now;
            if (!imp_find(src, sizeof src)) src[0] = 0;
        }
        if (src[0]) { /* (found by the search, or chosen in the browser) */
            LOG("import: the disc files in %s", src);
            imp_draw(IS_MAKE, 0, "");
            if (imp_make(src, err, sizeof err)) {
                double t0 = plat_time();
                while (plat_time() - t0 < 2.5) {
                    pump(0);
                    imp_draw(IS_DONE, 1, "");
                }
                return;
            }
            LOG("import failed: %s", err);
            state = IS_FAIL;
        }
        if (state == IS_FAIL && ok_p) state = IS_FIND, t_find = 0;
        imp_draw(state, 0, err);
        usleep(16000);
    }
}
