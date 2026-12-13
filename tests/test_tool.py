#!/usr/bin/env python3
"""PC tests of tool/carimage_tool.c (built for the PC with ASan/UBSan) on a fake head unit tree (--root):
  - MINI F60: 4 targets (F60 and F60 PHEV, big and small) found from carplay.ini Model=F60-..., the F54 ones not;
  - the live files are hard links to the repository copies (as on the car): after apply the repository copies are
    byte-for-byte the same as before, the live ones are new files;
  - factory copies: the auto-hero 1 kit backup wins over a repository copy that the kit overwrote through the hard link;
  - prepare: auto (exact for a 512x256 picture, fitted for another size), exact refused for wrong sizes, opaque refused (auto; --mode exact keeps it);
  - apply refuses a prepared folder changed after the preparation, or prepared for another car;
  - restore puts every factory file back; probation: 3 short starts restore by themselves, healthy starts end it;
  - BMW F22: the My vehicle picture (378 x 243) under bmw/ and bmwm/.
Usage: python3 tests/test_tool.py /tmp/carimage-tool-host
"""
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw

EXE = sys.argv[1] if len(sys.argv) > 1 else "/tmp/carimage-tool-host"
ENV = dict(os.environ, ASAN_OPTIONS="detect_leaks=1")
FAIL, N = [], [0]
U = "/mnt/user-data/uploads"
FAC_BIG = f"{U}/hero-f60/id6_f60_herographic.png"
FAC_SMALL = f"{U}/hero-f60/id6_f60_smallherographic.png"
FAC_PBIG = f"{U}/hero-f60/id6_f60phev_herographic.png"
FAC_PSMALL = f"{U}/hero-f60/id6_f60phev_smallherographic.png"
OWN_BIG = f"{U}/auto-hero/id6_f60_herographic.png"
OWN_SMALL = f"{U}/auto-hero/id6_f60_smallherographic.png"
HERO = "mini/id6l/assetDB/2DWidgets/Hero/512x256"


def check(name, ok, info=""):
    N[0] += 1
    if not ok:
        FAIL.append(f"{name}: {info}")
        print("FAIL", name, str(info)[-800:])
    else:
        print("ok  ", name)


def tool(root, *args):
    out = os.path.join(root, "report.txt")
    r = subprocess.run([EXE, *args, "--root", root, "--out", out], capture_output=True, text=True, env=ENV)
    rep = {}
    if os.path.exists(out):
        for line in open(out, encoding="utf-8", errors="replace"):
            if "=" in line:
                k, v = line.rstrip("\n").split("=", 1)
                rep[k] = v
    if "AddressSanitizer" in r.stderr or "runtime error" in r.stderr:
        rep["SANITIZER"] = r.stderr[-1500:]
    return r.returncode, rep


def b(p):
    return open(p, "rb").read()


def mini_root(kit=False, kit_overwrote_repo=False):
    root = tempfile.mkdtemp(prefix="cip-")
    ro = os.path.join(root, "opt/hmi/ID5/data/ro")
    repo = os.path.join(root, "fs/sda0/repository/istep/opt/hmi/ID5/data/ro")
    for model, files in [("F60", [FAC_BIG, FAC_SMALL, FAC_PBIG, FAC_PSMALL]), ("F54", [FAC_BIG, FAC_SMALL])]:
        for f in files:
            name = os.path.basename(f).replace("f60", model.lower())
            rel = f"{HERO}/Hero_ID6_{model}/{name}"
            os.makedirs(os.path.dirname(os.path.join(repo, rel)), exist_ok=True)
            os.makedirs(os.path.dirname(os.path.join(ro, rel)), exist_ok=True)
            shutil.copy(f, os.path.join(repo, rel))
            os.link(os.path.join(repo, rel), os.path.join(ro, rel))          # live file = hard link, as on the car
    os.makedirs(os.path.join(ro, "Plugins/Fake"), exist_ok=True)
    shutil.copy(FAC_BIG, os.path.join(ro, "Plugins/Fake/hero_f60.png"))     # Plugins is never a target
    os.makedirs(os.path.join(root, "var/opt/conn/carplay"), exist_ok=True)
    open(os.path.join(root, "var/opt/conn/carplay/carplay.ini"), "w").write("[General]\nManufacturer=BMW\nModel=F60-NBTEvo-0717\n")
    if kit:
        os.makedirs(os.path.join(root, "opt/aa/hero-backup"), exist_ok=True)
        shutil.copy(FAC_BIG, os.path.join(root, "opt/aa/hero-backup/id6_f60_herographic.png"))
        shutil.copy(FAC_SMALL, os.path.join(root, "opt/aa/hero-backup/id6_f60_smallherographic.png"))
        if kit_overwrote_repo:                       # cp over the hard link: live AND repository changed
            for f, own in [("id6_f60_herographic.png", OWN_BIG), ("id6_f60_smallherographic.png", OWN_SMALL)]:
                with open(os.path.join(ro, f"{HERO}/Hero_ID6_F60/{f}"), "r+b") as fh:
                    fh.truncate(0)
                    fh.write(b(own))
    return root


# ---- scan
root = mini_root()
rc, rep = tool(root, "scan")
check("scan rc", rc == 0 and rep.get("result") == "ok", rep)
check("scan series", rep.get("series") == "F60" and "Model=F60-NBTEvo-0717" in rep.get("series_from", ""), rep)
rels = sorted(rep.get(f"t{i}.rel", "") for i in range(int(rep.get("targets", 0))))
check("scan 4 F60 targets only", len(rels) == 4 and all("Hero_ID6_F60/" in r for r in rels) and not any("Plugins" in r for r in rels), rels)
check("scan all original from repository", all(rep.get(f"t{i}.state") == "originale" and rep.get(f"t{i}.factory") == "repository" for i in range(4)), rep)
check("no sanitizer", "SANITIZER" not in rep, rep.get("SANITIZER", ""))

# ---- prepare auto with the owner's 512x256 picture: exact
work = os.path.join(root, "var/opt/carimageplus/work")
rc, rep = tool(root, "prepare", OWN_BIG, work)
check("prepare own big rc", rc == 0 and rep.get("prepared") == "4", rep)
modes = [rep.get(f"t{i}.mode") for i in range(4)]
check("prepare own big exact everywhere", modes == ["esatta"] * 4, modes)
check("preview written", os.path.exists(os.path.join(work, "preview.png")), rep)
pv = Image.open(os.path.join(work, "preview.png"))
check("preview size", pv.size == (860, 223), pv.size)
pv.save("/tmp/cip_preview_exact.png")
same_px = Image.open(os.path.join(work, "t0.png")).convert("RGBA").tobytes() == Image.open(OWN_BIG).convert("RGBA").tobytes()
check("exact keeps the pixels", same_px)

# ---- apply: repository untouched, live new
repo_before = {r: b(os.path.join(root, "fs/sda0/repository/istep/opt/hmi/ID5/data/ro", r)) for r in rels}
rc, rep = tool(root, "apply", work)
check("apply rc", rc == 0 and rep.get("installed") == "4", rep)
for r in rels:
    live = os.path.join(root, "opt/hmi/ID5/data/ro", r)
    repf = os.path.join(root, "fs/sda0/repository/istep/opt/hmi/ID5/data/ro", r)
    check(f"repository unchanged {os.path.basename(r)}", b(repf) == repo_before[r])
    check(f"live replaced, link broken {os.path.basename(r)}", os.stat(live).st_ino != os.stat(repf).st_ino and b(live) != repo_before[r])
check("no tmp left", not any(f.endswith(".cip-new") for _, _, fs in os.walk(os.path.join(root, "opt")) for f in fs))
check("factory copies saved", len(os.listdir(os.path.join(root, "var/opt/carimageplus/factory"))) == 4)
check("probation started", open(os.path.join(root, "var/opt/carimageplus/probation")).read().strip() == "0 0")
rc, rep = tool(root, "scan")
check("scan after apply: modified, factory from backup", all(rep.get(f"t{i}.state") == "modificata" and rep.get(f"t{i}.factory") == "backup" for i in range(4)), rep)

# ---- probation: healthy, healthy, short, short, healthy... ; then 3 short -> restore
tool(root, "started"); tool(root, "healthy")
check("probation after 1 healthy", open(os.path.join(root, "var/opt/carimageplus/probation")).read().strip() == "0 1")
for _ in range(2):
    tool(root, "started")
check("probation 2 short", open(os.path.join(root, "var/opt/carimageplus/probation")).read().strip() == "2 1")
rc, rep = tool(root, "started")
check("3 short starts -> automatic restore", rc == 20 and rep.get("result") == "ok" and rep.get("restored") == "4", (rc, rep))
check("probation gone", not os.path.exists(os.path.join(root, "var/opt/carimageplus/probation")))
check("live back to factory", all(b(os.path.join(root, "opt/hmi/ID5/data/ro", r)) == repo_before[r] for r in rels))
rc, rep = tool(root, "started")
check("started without probation: nothing", rc == 0 and "targets" not in rep, rep)

# ---- prepare fit (2000x1000 transparent car), apply, healthy x3 ends probation, restore by hand
big = Image.new("RGBA", (2000, 1000), (0, 0, 0, 0))
d = ImageDraw.Draw(big)
d.rounded_rectangle((300, 300, 1700, 800), 120, fill=(200, 30, 30, 255))
d.ellipse((450, 700, 700, 950), fill=(10, 10, 10, 255))
d.ellipse((1300, 700, 1550, 950), fill=(10, 10, 10, 255))
src = os.path.join(root, "car2000.png")
big.save(src)
rc, rep = tool(root, "prepare", src, work)
check("prepare fit", rc == 0 and all(rep.get(f"t{i}.mode") == "adattata" for i in range(4)), rep)
Image.open(os.path.join(work, "preview.png")).save("/tmp/cip_preview_fit.png")
rc, rep = tool(root, "apply", work)
check("apply fit", rc == 0, rep)
for _ in range(3):
    tool(root, "started"); tool(root, "healthy")
check("3 healthy starts end probation", not os.path.exists(os.path.join(root, "var/opt/carimageplus/probation")))
rc, rep = tool(root, "restore")
check("restore by hand", rc == 0 and rep.get("restored") == "4", rep)
check("live = factory after restore", all(b(os.path.join(root, "opt/hmi/ID5/data/ro", r)) == repo_before[r] for r in rels))
rc, rep = tool(root, "restore")
check("restore twice: nothing to do", rc == 0 and rep.get("restored") == "0", rep)

# ---- exact refused on wrong size, opaque refused on fit, damaged refused
rc, rep = tool(root, "prepare", src, work, "--mode", "exact")
check("exact refused for 2000x1000", rc == 11 and "misure diverse" in rep.get("t0.result", ""), rep)
op = os.path.join(root, "opaque.png")
Image.new("RGB", (900, 400), (10, 120, 30)).save(op)
rc, rep = tool(root, "prepare", op, work)
check("opaque refused", rc == 11 and "sfondo non trasparente" in rep.get("t0.result", ""), rep)
Image.new("RGB", (512, 256), (200, 40, 40)).save(op)
rc, rep = tool(root, "prepare", op, os.path.join(root, "w-op2"))
check("opaque 512x256 refused in auto", rc == 11 and "sfondo non trasparente" in rep.get("t0.result", ""), rep)
rc, rep = tool(root, "prepare", op, os.path.join(root, "w-op3"), "--mode", "exact")
check("opaque 512x256 kept with --mode exact", rc == 0 and rep.get("t0.mode") == "esatta", rep)
bad = os.path.join(root, "bad.png")
data = bytearray(b(OWN_BIG))
data[5000] ^= 0xFF
open(bad, "wb").write(data)
rc, rep = tool(root, "prepare", bad, work)
check("damaged refused", rc == 11 and ("CRC" in rep.get("message", "") or "rovinat" in rep.get("message", "")), rep)

# ---- apply refuses a changed prepared folder, and a folder prepared for another car
rc, rep = tool(root, "prepare", OWN_SMALL, work)
with open(os.path.join(work, "t1.png"), "r+b") as fh:
    fh.seek(100); fh.write(b"\x00\x01")
rc, rep = tool(root, "apply", work)
check("apply refuses changed file", rc == 11 and "cambiato o rovinato" in rep.get("message", ""), rep)
check("nothing changed after refusal", all(b(os.path.join(root, "opt/hmi/ID5/data/ro", r)) == repo_before[r] for r in rels))
rc, rep = tool(root, "prepare", OWN_SMALL, work, "--series", "F54")
rc, rep = tool(root, "apply", work)
check("apply refuses another car's folder", rc == 12, rep)

# ---- the auto-hero 1 kit overwrote live and repository through the hard link: its backup is the factory
root2 = mini_root(kit=True, kit_overwrote_repo=True)
rc, rep = tool(root2, "scan")
ok = True
for i in range(int(rep.get("targets", 0))):
    r = rep.get(f"t{i}.rel")
    if r.endswith("f60_herographic.png") or r.endswith("f60_smallherographic.png"):
        ok = ok and rep.get(f"t{i}.factory") == "kit-auto-hero" and rep.get(f"t{i}.state") == "modificata" and "repository" in rep.get(f"t{i}.note", "")
    else:
        ok = ok and rep.get(f"t{i}.factory") == "repository" and rep.get(f"t{i}.state") == "originale"
check("kit backup wins over the overwritten repository", ok, rep)
rc, rep = tool(root2, "restore")
check("restore from the kit backup", rc == 0 and rep.get("restored") == "2", rep)
check("restored = real factory", b(os.path.join(root2, "opt/hmi/ID5/data/ro", f"{HERO}/Hero_ID6_F60/id6_f60_herographic.png")) == b(FAC_BIG))

# ---- BMW F22: My vehicle picture 378x243 under bmw and bmwm
root3 = tempfile.mkdtemp(prefix="cip-bmw-")
car = Image.new("RGBA", (378, 243), (0, 0, 0, 0))
d = ImageDraw.Draw(car)
d.rounded_rectangle((40, 80, 340, 190), 40, fill=(30, 30, 160, 255))
for brand in ("bmw", "bmwm"):
    rel = f"{brand}/id6l/assetDB/Domains/Main/Heroes/hero_myvehicle_F22/id6hero_f22.png"
    for base in ("opt/hmi/ID5/data/ro", "fs/sda0/repository/istep/opt/hmi/ID5/data/ro"):
        os.makedirs(os.path.dirname(os.path.join(root3, base, rel)), exist_ok=True)
        car.save(os.path.join(root3, base, rel))
os.makedirs(os.path.join(root3, "var/opt/conn/carplay"), exist_ok=True)
open(os.path.join(root3, "var/opt/conn/carplay/carplay.ini"), "w").write("Model=F22-NBTEvo-0716\n")
rc, rep = tool(root3, "scan")
check("BMW F22 two targets 378x243", rc == 0 and rep.get("targets") == "2" and rep.get("t0.size") == "378x243", rep)
rc, rep = tool(root3, "prepare", src, os.path.join(root3, "w"))
check("BMW fit", rc == 0 and rep.get("prepared") == "2", rep)
Image.open(os.path.join(root3, "w", "preview.png")).save("/tmp/cip_preview_bmw.png")

# ---- the Model= line in its shortest forms (request 1800 of the emulator: "Model=F60" was refused), and wrong ones
for line, ok in [("Model=F60\n", True), ("Model=F60", True), ("Model=F60\r\n", True), ("[General]\r\nModel=F60-NBTEvo-0717\r\n", True),
                 ("Model=F601\n", False), ("Model=f60\n", False), ("Model=F6\n", False), ("model=F60\n", False), ("Manufacturer=BMW\n", False)]:
    rootm = mini_root()
    open(os.path.join(rootm, "var/opt/conn/carplay/carplay.ini"), "w", newline="").write(line)
    rc, rep = tool(rootm, "scan")
    good = rc == 0 and rep.get("series") == "F60" and rep.get("targets") == "4"
    bad = rc == 12 and "carplay.ini" in rep.get("message", "")
    check("carplay.ini " + repr(line) + (" accepted" if ok else " refused"), good if ok else bad, rep)
    shutil.rmtree(rootm)

# ---- no carplay.ini
root4 = mini_root()
os.unlink(os.path.join(root4, "var/opt/conn/carplay/carplay.ini"))
rc, rep = tool(root4, "scan")
check("no carplay.ini: clear error", rc == 12 and "carplay.ini" in rep.get("message", ""), rep)
rc, rep = tool(root4, "scan", "--series", "F60")
check("--series without carplay.ini", rc == 0 and rep.get("targets") == "4", rep)

print(f"{N[0] - len(FAIL)}/{N[0]} passed")
sys.exit(1 if FAIL else 0)
