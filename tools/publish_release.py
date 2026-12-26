"""Puts dist/<version>/ (tools/make_release.py) on GitHub and takes the older releases away. Everything must be committed first.

    python -I tools/publish_release.py ["what is new, one line"] [--pc | --android | --rest]

1. pushes main, makes the release <version> with every file of dist/<version>/ (a draft until all files are up and have the right size)
2. commits update.txt in the repository's root and pushes it: from now on the games out there find the update
3. deletes the older releases and their tags (--pc / --android, made with the same in make_release.py: they stay - the other systems'
   files are there; --android is not marked "latest" either: that stays the one with the PC game)
--rest: the whole release after an --android one of the same version - the missing files go into it
Signs in with what git itself uses for github.com (git credential)."""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import update_list  # noqa: E402

ROOT = update_list.ROOT
API = "https://api.github.com/repos/" + update_list.REPO


def git(*a, **k):
    return subprocess.run(["git"] + list(a), cwd=ROOT, check=True, capture_output=True, text=True, **k).stdout.strip()


def token():
    for l in git("credential", "fill", input="protocol=https\nhost=github.com\n\n").splitlines():
        if l.startswith("password="):
            return l[9:]
    sys.exit("git has no sign-in for github.com")


def call(method, url, body=None, kind="application/json"):
    data = json.dumps(body).encode() if isinstance(body, dict) else body
    r = urllib.request.Request(url, data, {"Authorization": "Bearer " + TOKEN, "Accept": "application/vnd.github+json",
                                           "Content-Type": kind, "User-Agent": "release-tool"}, method=method)
    try:
        with urllib.request.urlopen(r, timeout=600) as f:
            t = f.read()
            return json.loads(t) if t else None
    except urllib.error.HTTPError as e:
        sys.exit("%s %s: %d %s" % (method, url.split("?")[0], e.code, e.read()[:300].decode("utf-8", "replace")))


def main():
    global TOKEN
    pc, android = "--pc" in sys.argv, "--android" in sys.argv
    rest = "--rest" in sys.argv
    note = [a for a in sys.argv[1:] if a not in ("--pc", "--android", "--rest")]
    ver = update_list.version()[0]
    d = os.path.join(ROOT, "dist", ver)
    if git("status", "--porcelain"):
        sys.exit("commit everything first")
    if ("version " + ver) not in open(os.path.join(d, "update.txt"), encoding="ascii").read().split("\n"):
        sys.exit("dist/%s is not that version" % ver)
    has = [os.path.exists(os.path.join(d, f)) for f in ("pc-brw.exe", "wii-boot.dol", "RedbeardRacers.apk")]
    if has != ([True, False, False] if pc else [False, False, True] if android else [True, True, True]):
        sys.exit("dist/%s and --pc / --android do not fit" % ver)
    TOKEN = token()
    if call("GET", API)["private"]:
        sys.exit("the repository is private: the games can't read update.txt or the files")
    old = call("GET", API + "/releases?per_page=100")
    out = [r for r in old if r["tag_name"] == ver and not r["draft"]]
    if rest and not out:
        sys.exit("release %s is not out yet: without --rest" % ver)
    if out and not rest:
        sys.exit("release %s is out already - count src/core/version.h up" % ver)
    git("push", "origin", "main")
    old = [r for r in old if r not in out]
    up = {a["name"]: a for a in out[0]["assets"]} if rest else {}
    rel = out[0] if rest else call("POST", API + "/releases", {"tag_name": ver, "target_commitish": git("rev-parse", "HEAD"), "name": "Redbeard Racers " + ver,
                                          "body": note[0] if note else "", "draft": True})
    for f in sorted(os.listdir(d)):
        if f == "update.txt":
            continue
        b = open(os.path.join(d, f), "rb").read()
        if f in up:
            if up[f].get("digest") != "sha256:" + hashlib.sha256(b).hexdigest():
                sys.exit("%s in the release is another file than dist/%s's" % (f, ver))
            print("there already: " + f)
            continue
        a = call("POST", rel["upload_url"].split("{")[0] + "?name=" + urllib.parse.quote(f), b, "application/octet-stream")
        if a["size"] != len(b) or a["name"] != f:
            sys.exit("%s came up as %s, %d bytes" % (f, a["name"], a["size"]))
        print("up: %s (%.1f MB)" % (f, len(b) / 1048576.0), flush=True)
    call("PATCH", API + "/releases/%d" % rel["id"], {"draft": False, "make_latest": "false" if android else "true"})
    shutil.copyfile(os.path.join(d, "update.txt"), os.path.join(ROOT, "update.txt"))
    git("add", "update.txt")
    git("commit", "-m", "Release " + ver + (": all systems" if rest else ""))
    git("push", "origin", "main")
    for r in [] if pc or android else old:
        call("DELETE", API + "/releases/%d" % r["id"])
        if not r["draft"]:
            call("DELETE", API + "/git/refs/tags/" + r["tag_name"])
        print("deleted the old release " + r["tag_name"])
    git("fetch", "--prune", "--prune-tags", "origin")
    print("release %s is out" % ver)


if __name__ == "__main__":
    main()
