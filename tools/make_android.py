"""Builds the Android TV version: build-android/RedbeardRacers.apk (no Gradle, no Java code - a NativeActivity).

  python -I tools/make_android.py                 # build the APK (armeabi-v7a + arm64-v8a)
  python -I tools/make_android.py --install       # ... and install it on the connected device (adb install -r)
  python -I tools/make_android.py --data          # ... and copy the game data to the device (only what changed)
  python -I tools/make_android.py --run           # ... and start it
  python -I tools/make_android.py --emu           # x86 + x86_64 too (the Android emulator)
  python -I tools/make_android.py --stick F:      # the APK + data1.cab/.hdr from the disc on a USB stick (a normal install)

Needs the Android SDK (build-tools, platforms/android-35, ndk, cmake) and a JDK (keytool, apksigner); found from
ANDROID_HOME / JAVA_HOME or the default places under %LOCALAPPDATA%\\Android. The APK is signed with a local key that is
made on first use (local/android/release.keystore - keep it: an update must be signed with the same key).

The APK holds our own data (assets/own/: songs, radio, voices, sound effects, the loading pictures, the languages - as
tools/make_release.py's own files, from gamedata/out/pc) and used_files.txt. The game makes the rest itself from the disc
files on a USB stick (src/platform/android_import.c + src/rip/rip.c). --data copies a finished data folder with adb
instead (pack.bin, load/, music/, radio/ -> /sdcard/Android/data/<package>/files/, marked own.txt = dev: left alone).
An env.txt there sets test hooks (KEY=VALUE lines)."""
import argparse
import glob
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import update_list  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKAGE = "com.redbeardracers.game"
OUT = os.path.join(ROOT, "build-android")
KEYSTORE = os.path.join(ROOT, "local", "android", "release.keystore")
KEY_PASS = "redbeard"
DEVICE_DIR = "/sdcard/Android/data/%s/files" % PACKAGE


def sdk_root():
    for p in (os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"),
              os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "Sdk")):
        if p and os.path.isdir(os.path.join(p, "build-tools")):
            return p
    sys.exit("Android SDK not found (set ANDROID_HOME)")


def newest(pattern):
    found = sorted(glob.glob(pattern), key=lambda p: [int(x) if x.isdigit() else 0 for x in os.path.basename(p).replace("-", ".").split(".")])
    if not found:
        sys.exit("not found: " + pattern)
    return found[-1]


def java_home():
    for p in (os.environ.get("JAVA_HOME"), os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "jdk17")):
        if p and os.path.isfile(os.path.join(p, "bin", "keytool.exe" if os.name == "nt" else "keytool")):
            return p
    sys.exit("JDK not found (set JAVA_HOME)")


def run(cmd, **kw):
    print(">", " ".join('"%s"' % c if " " in c else c for c in cmd), flush=True)
    r = subprocess.run(cmd, **kw)
    if r.returncode:
        sys.exit("failed (%d)" % r.returncode)
    return r


def exe(p):
    return p + (".exe" if os.name == "nt" else "")


def build_lib(sdk, abi):
    ndk = newest(os.path.join(sdk, "ndk", "*"))
    cm = newest(os.path.join(sdk, "cmake", "*"))
    bdir = os.path.join(OUT, abi)
    if not os.path.isfile(os.path.join(bdir, "build.ninja")):
        run([exe(os.path.join(cm, "bin", "cmake")), "-S", ROOT, "-B", bdir, "-G", "Ninja",
             "-DCMAKE_MAKE_PROGRAM=" + exe(os.path.join(cm, "bin", "ninja")),
             "-DCMAKE_TOOLCHAIN_FILE=" + os.path.join(ndk, "build", "cmake", "android.toolchain.cmake"),
             "-DANDROID_ABI=" + abi, "-DANDROID_PLATFORM=android-26", "-DCMAKE_BUILD_TYPE=Release"])
    run([exe(os.path.join(cm, "bin", "cmake")), "--build", bdir, "-j", "2"])
    lib = os.path.join(bdir, "libbrw.so")
    stripped = os.path.join(OUT, "lib", abi, "libbrw.so")
    os.makedirs(os.path.dirname(stripped), exist_ok=True)
    strip = exe(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "windows-x86_64" if os.name == "nt" else "linux-x86_64", "bin", "llvm-strip"))
    run([strip, "--strip-unneeded", "-o", stripped, lib])
    return stripped


def keystore(jdk):
    if os.path.isfile(KEYSTORE):
        return
    os.makedirs(os.path.dirname(KEYSTORE), exist_ok=True)
    run([exe(os.path.join(jdk, "bin", "keytool")), "-genkeypair", "-keystore", KEYSTORE, "-alias", "redbeard",
         "-keyalg", "RSA", "-keysize", "2048", "-validity", "36500", "-storepass", KEY_PASS, "-keypass", KEY_PASS,
         "-dname", "CN=Redbeard Racers"])


OWN_DIRS = ("music", "radio", "voices_tts", "sfx", "load")
LANG = ("da.txt", "en.txt", "zh.txt", "zh_font.bin", "OFL.txt")


def own_files(data):
    """our own data in the APK (as tools/make_release.py's own_files("pc"), the PC's loading pictures only) + the languages"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "ripper"))
    import rip  # noqa: E402
    disc = {"music/%s.bra" % m for m in rip.MUSIC}
    out = []
    for d in OWN_DIRS:
        for dp, _dn, fn in os.walk(os.path.join(data, d)):
            for f in fn:
                rel = os.path.relpath(os.path.join(dp, f), data).replace("\\", "/")
                if rel in disc or (d == "load" and not (f.endswith(".bra") or f.startswith("pc_"))):
                    continue
                if d in ("music", "radio", "voices_tts") and open(os.path.join(data, rel), "rb").read(4) != b"BRA3":
                    sys.exit("%s is not Ogg Vorbis yet - run tools/make_pack.py on %s first" % (rel, data))
                out.append(rel)
    out += ["lang/" + f for f in LANG]
    return sorted(out)


def stage_assets(data):
    """build-android/assets: own/<files>, own_files.txt (the list), own_stamp.txt (a hash of them all) and used_files.txt"""
    dst = os.path.join(OUT, "assets")
    shutil.rmtree(dst, ignore_errors=True)
    files = own_files(data)
    h = hashlib.md5()
    for rel in files:
        b = open(os.path.join(data, rel), "rb").read()
        h.update(rel.encode() + b"\0" + hashlib.md5(b).digest())
        d = os.path.join(dst, "own", rel)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        with open(d, "wb") as f:
            f.write(b)
    used = os.path.join(ROOT, "gamedata", "out", "used_files.txt")
    shutil.copyfile(used, os.path.join(dst, "used_files.txt"))
    h.update(open(used, "rb").read())
    with open(os.path.join(dst, "own_files.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(files) + "\n")
    with open(os.path.join(dst, "own_stamp.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(h.hexdigest()[:16] + "\n")
    print("assets: %d own files, %.1f MB" % (len(files), sum(os.path.getsize(os.path.join(dst, "own", r)) for r in files) / 1e6))
    return dst


def build_apk(sdk, jdk, abis, version, data):
    bt = newest(os.path.join(sdk, "build-tools", "*"))
    plat = newest(os.path.join(sdk, "platforms", "android-*"))
    libs = {abi: build_lib(sdk, abi) for abi in abis}
    tmp = os.path.join(OUT, "apk")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    flat = os.path.join(tmp, "res.zip")
    run([exe(os.path.join(bt, "aapt2")), "compile", "--dir", os.path.join(ROOT, "android", "res"), "-o", flat])
    unsigned = os.path.join(tmp, "unsigned.apk")
    v = [int(x) for x in (version + ".0").split(".")[:3]]
    code = (v[0] * 1000 + v[1]) * 100 + v[2]  # (must never go down: 1.0 and 1.1 were 1000 and 1001)
    assets = stage_assets(data)
    run([exe(os.path.join(bt, "aapt2")), "link", "-o", unsigned, "-I", os.path.join(plat, "android.jar"),
         "--manifest", os.path.join(ROOT, "android", "AndroidManifest.xml"), "--version-code", str(code),
         "--version-name", version, "--replace-version",
         # (a TV's home screen keeps the pictures by their number: new pictures = new names and numbers there)
         "--stable-ids", os.path.join(ROOT, "android", "stable_ids.txt"), "-A", assets, "--no-compress", flat])
    env = dict(os.environ, JAVA_HOME=jdk, PATH=os.path.join(jdk, "bin") + os.pathsep + os.environ.get("PATH", ""))
    cls = os.path.join(tmp, "classes")  # (the one Java class: android/java)
    src = glob.glob(os.path.join(ROOT, "android", "java", "**", "*.java"), recursive=True)
    run([exe(os.path.join(jdk, "bin", "javac")), "-nowarn", "--release", "8", "-encoding", "UTF-8", "-cp", os.path.join(plat, "android.jar"), "-d", cls] + src)
    run([os.path.join(bt, "d8.bat" if os.name == "nt" else "d8"), "--release", "--min-api", "26", "--lib", os.path.join(plat, "android.jar"), "--output", tmp]
        + glob.glob(os.path.join(cls, "**", "*.class"), recursive=True), env=env)
    with zipfile.ZipFile(unsigned, "a", zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(tmp, "classes.dex"), "classes.dex")
        for abi, lib in libs.items():
            z.write(lib, "lib/%s/libbrw.so" % abi)
    aligned = os.path.join(tmp, "aligned.apk")
    run([exe(os.path.join(bt, "zipalign")), "-p", "-f", "4", unsigned, aligned])
    keystore(jdk)
    apk = os.path.join(OUT, "RedbeardRacers.apk")
    signer = os.path.join(bt, "apksigner.bat" if os.name == "nt" else "apksigner")
    run([signer, "sign", "--ks", KEYSTORE, "--ks-pass", "pass:" + KEY_PASS, "--key-pass", "pass:" + KEY_PASS,
         "--out", apk, aligned], env=env)
    print("APK: %s (%.1f MB)" % (apk, os.path.getsize(apk) / 1e6))
    return apk


def adb_cmd(sdk, serial):
    a = [exe(os.path.join(sdk, "platform-tools", "adb"))]
    return a + (["-s", serial] if serial else [])


def data_files(data):
    """the files the TV reads: the pack, the loading pictures, the loading songs, the music and the radio"""
    out = ["pack.bin"] + [os.path.basename(p) for p in glob.glob(os.path.join(data, "loading*.img"))]
    for p in glob.glob(os.path.join(data, "load", "*")):
        n = os.path.basename(p)
        if n.startswith("pc_") or n.endswith(".bra"):
            out.append("load/" + n)
    for d in ("music", "radio"):
        for base, _, files in os.walk(os.path.join(data, d)):
            for n in files:
                out.append(os.path.relpath(os.path.join(base, n), data).replace("\\", "/"))
    return sorted(out)


def push_data(sdk, serial, data):
    """copies what changed since the last push (a list of sizes + times kept in build-android/pushed_<serial>.txt)"""
    adb = adb_cmd(sdk, serial)
    files = data_files(data)
    if not os.path.isfile(os.path.join(data, "pack.bin")):
        sys.exit("no pack.bin in %s (tools/make_pack.py)" % data)
    state = os.path.join(OUT, "pushed_%s.txt" % hashlib.md5((serial or "default").encode()).hexdigest()[:8])
    old = {}
    if os.path.isfile(state):
        for line in open(state, encoding="utf-8"):
            k, _, v = line.rstrip("\n").partition("\t")
            old[k] = v
    run(adb + ["shell", "mkdir -p %s && echo dev > %s/own.txt" % (DEVICE_DIR, DEVICE_DIR)])  # (the game leaves this data alone)
    todo = [f for f in files if old.get(f) != "%d %d" % (os.path.getsize(os.path.join(data, f)), int(os.path.getmtime(os.path.join(data, f))))]
    dirs = sorted({os.path.dirname(f) for f in files} - {""})
    run(adb + ["shell", "mkdir", "-p", DEVICE_DIR] + ["%s/%s" % (DEVICE_DIR, d) for d in dirs])
    print("data: %d of %d files to copy" % (len(todo), len(files)))
    for i, f in enumerate(todo):
        if i % 25 == 0:
            print("  %d / %d" % (i, len(todo)), flush=True)
        r = subprocess.run(adb + ["push", os.path.join(data, f), "%s/%s" % (DEVICE_DIR, f)], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        if r.returncode:
            sys.exit("adb push %s: %s" % (f, r.stderr.decode(errors="replace").strip()))
        old[f] = "%d %d" % (os.path.getsize(os.path.join(data, f)), int(os.path.getmtime(os.path.join(data, f))))
        with open(state, "w", encoding="utf-8") as fh:
            fh.writelines("%s\t%s\n" % kv for kv in sorted(old.items()))


def make_stick(apk, disc, stick):
    """the USB stick for a TV box, as a player makes it: RedbeardRacers.apk (install it with a file manager) and the folder
    RedbeardRacers with data1.cab + data1.hdr from the disc (the game makes its data from them on its first start)"""
    root = stick if len(stick) > 2 else stick.rstrip(":/\\") + ":/"
    shutil.copyfile(apk, os.path.join(root, "RedbeardRacers.apk"))
    dst = os.path.join(root, "RedbeardRacers")
    os.makedirs(dst, exist_ok=True)
    if all(os.path.isfile(os.path.join(dst, n)) for n in ("data1.cab", "data1.hdr")):
        print("stick %s: the APK copied (the disc files are there)" % root)
        return
    sys.path.insert(0, os.path.join(ROOT, "tools", "ripper"))
    import rip  # noqa: E402
    if disc.lower().endswith(".iso"):
        rip.iso_extract(disc, ("data1.hdr", "data1.cab"), dst)
    else:
        for n in ("data1.hdr", "data1.cab"):
            shutil.copyfile(os.path.join(disc, n), os.path.join(dst, n))
    print("stick %s: the APK + data1.cab and data1.hdr copied" % root)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install", action="store_true", help="install the APK on the device")
    ap.add_argument("--data", action="store_true", help="copy the game data to the device")
    ap.add_argument("--run", action="store_true", help="start the game on the device")
    ap.add_argument("--emu", action="store_true", help="build x86 + x86_64 too (emulator)")
    ap.add_argument("--abi", action="append", help="only these ABIs")
    ap.add_argument("--serial", help="adb device (ip:port or serial)")
    ap.add_argument("--version", default=update_list.version()[0], help="default: src/core/version.h")
    ap.add_argument("--stick", help="a USB stick (drive or folder): the APK + RedbeardRacers/data1.cab + data1.hdr on it")
    ap.add_argument("--disc", default=os.path.join(ROOT, "temp", "LEGO Racers.iso"), help="the disc for --stick (.iso or folder)")
    ap.add_argument("--datadir", default=os.path.join(ROOT, "gamedata", "out", "pc"))
    ap.add_argument("--no-build", action="store_true")
    a = ap.parse_args()
    sdk, jdk = sdk_root(), java_home()
    abis = a.abi or (["armeabi-v7a", "arm64-v8a"] + (["x86", "x86_64"] if a.emu else []))
    apk = os.path.join(OUT, "RedbeardRacers.apk")
    if not a.no_build:
        apk = build_apk(sdk, jdk, abis, a.version, a.datadir)
    if a.stick:
        make_stick(apk, a.disc, a.stick)
    adb = adb_cmd(sdk, a.serial)
    if a.install:
        run(adb + ["install", "-r", apk])
    if a.data:
        push_data(sdk, a.serial, a.datadir)
    if a.run:
        run(adb + ["shell", "am", "start", "-n", PACKAGE + "/android.app.NativeActivity"])


if __name__ == "__main__":
    main()
