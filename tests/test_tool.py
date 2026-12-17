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
modes = {rep.get(f"t{i}.rel", "").rsplit("/", 1)[-1]: rep.get(f"t{i}.mode") for i in range(4)}
check("one 512x256 PNG of the big tile: big ones kept, small ones made from it (request of 14/12)",
      modes == {"id6_f60_herographic.png": "esatta", "id6_f60phev_herographic.png": "esatta",
                "id6_f60_smallherographic.png": "adattata", "id6_f60phev_smallherographic.png": "adattata"}, modes)
for i in range(4):
    if "_smallhero" in rep.get(f"t{i}.rel", ""):
        sm = Image.open(os.path.join(work, f"t{i}.png")).convert("RGBA").split()[3].point(lambda v: 255 if v > 128 else 0).getbbox()
        fb = Image.open(FAC_SMALL).convert("RGBA").split()[3].point(lambda v: 255 if v > 128 else 0).getbbox()
        check("small made from the big one stands where the factory small car stands", abs(sm[3] - fb[3]) <= 3 and abs((sm[0] + sm[2]) - (fb[0] + fb[2])) <= 8, (sm, fb))
        break
check("preview written", os.path.exists(os.path.join(work, "preview.png")), rep)
pv = Image.open(os.path.join(work, "preview.png"))
check("preview size", pv.size == (860, 223), pv.size)
pv.save("/tmp/cip_preview_exact.png")
big_i = [i for i in range(4) if rep.get(f"t{i}.rel", "").endswith("/id6_f60_herographic.png")][0]
same_px = Image.open(os.path.join(work, f"t{big_i}.png")).convert("RGBA").tobytes() == Image.open(OWN_BIG).convert("RGBA").tobytes()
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

# ---- the F60 as the emulator has it (request 1935): also the iDrive 5 picture of the main menu (376x376), a decoy in
#      widgetasset (never walked), the short texts for the iDrive rows, the preview not cut, refusals without the walk
root5 = mini_root()
ID5 = "mini/id5/assetDB/Vehicle/hero_myvehicle/hero_myvehicle_f60/resources/hauptmenu_preview_mein_mini_car_f60.png"
sq = Image.new("RGBA", (376, 376), (0, 0, 0, 0))
car = Image.open(FAC_BIG).convert("RGBA")
car = car.crop(car.getbbox()).resize((356, 220))
sq.alpha_composite(car, (10, 146))
for base in ("opt/hmi/ID5/data/ro", "fs/sda0/repository/istep/opt/hmi/ID5/data/ro"):
    os.makedirs(os.path.dirname(os.path.join(root5, base, ID5)), exist_ok=True)
sq.save(os.path.join(root5, "fs/sda0/repository/istep/opt/hmi/ID5/data/ro", ID5))
os.link(os.path.join(root5, "fs/sda0/repository/istep/opt/hmi/ID5/data/ro", ID5), os.path.join(root5, "opt/hmi/ID5/data/ro", ID5))
decoy = os.path.join(root5, "opt/hmi/ID5/data/ro/mini/id6l/widgetasset/vehicles/F60/hero_f60.png")
os.makedirs(os.path.dirname(decoy), exist_ok=True)
shutil.copy(FAC_BIG, decoy)
rc, rep = tool(root5, "scan")
rels = [rep.get(f"t{i}.rel", "") for i in range(int(rep.get("targets", 0)))]
check("id5 picture is a target, widgetasset is not walked", rc == 0 and len(rels) == 5 and ID5 in rels and not any("widgetasset" in r for r in rels), rels)
check("no system_writable in the report", "system_writable" not in rep, rep)
w5 = os.path.join(root5, "w5")
rc, rep = tool(root5, "prepare", OWN_BIG, w5)
check("prepare 512x256 with the id5 picture: short text", rc == 0 and rep.get("short") == "5 pronte, alcune adattate all'auto", rep)
pv = Image.open(os.path.join(w5, "preview.png")).convert("RGBA")
pv.save("/tmp/cip_preview_id5.png")
check("preview: transparent card (corners)", pv.getpixel((0, 0))[3] == 0 and pv.getpixel((859, 0))[3] == 0, pv.getpixel((0, 0)))
low = max(pv.getpixel((x, y))[3] for x in range(0, 860, 2) for y in range(206, 223))
check("preview: the last 17 rows empty (no car, ring or shadow touches the row under the card)", low == 0, low)
left = pv.crop((0, 0, 430, 223)).split()[3]
check("preview: the id6 big picture first (left half not empty)", left.getextrema()[1] == 255, left.getextrema())
rc, rep = tool(root5, "prepare", OWN_BIG, w5, "--mode", "fit")
check("prepare fit: short text", rc == 0 and rep.get("short") == "5 pronte, adattate all'auto", rep)
op5 = os.path.join(root5, "opaca.png")
Image.new("RGB", (512, 256), (200, 40, 40)).save(op5)
rc, rep = tool(root5, "prepare", op5, w5)
check("opaque: short text", rc == 11 and rep.get("short") == "sfondo non trasparente", rep)
broken = os.path.join(root5, "rotta.png")
open(broken, "wb").write(b(OWN_BIG)[:3000])
logp = os.path.join(root5, "var/opt/carimageplus/carimage.log")
n0 = len(open(logp).read().splitlines())
rc, rep = tool(root5, "prepare", broken, w5)
newlog = open(logp).read().splitlines()[n0:]
check("broken PNG: short text, refused before the search", rc == 11 and rep.get("short") == "PNG rovinato" and not any("series" in l for l in newlog), (rep, newlog))
big = os.path.join(root5, "troppo.png")
Image.new("RGBA", (4100, 1000), (0, 0, 0, 0)).save(big)
n0 = len(open(logp).read().splitlines())
rc, rep = tool(root5, "prepare", big, w5)
newlog = open(logp).read().splitlines()[n0:]
check("too big: short text, refused before the search", rc == 11 and rep.get("short") == "troppo grande (max 4096 px)" and not any("series" in l for l in newlog), (rep, newlog))
rc, rep = tool(root5, "prepare", OWN_BIG, w5)
rc, rep = tool(root5, "apply", w5)
check("apply with 5 targets: short text", rc == 0 and rep.get("installed") == "5" and rep.get("short") == "fatto: si vede dopo il riavvio", rep)
check("probation file written whole", open(os.path.join(root5, "var/opt/carimageplus/probation")).read() == "0 0\n")
check("no probe file left", not os.path.exists(os.path.join(root5, "opt/hmi/ID5/data/ro/.cip-probe")))
rc, rep = tool(root5, "restore")
check("restore: short text", rc == 0 and rep.get("restored") == "5" and rep.get("short") == "fatto: si vede dopo il riavvio", rep)
rc, rep = tool(root5, "restore")
check("restore again: short text", rc == 0 and rep.get("short") == "niente da rimettere", rep)
os.unlink(os.path.join(root5, "var/opt/conn/carplay/carplay.ini"))
rc, rep = tool(root5, "scan")
check("no carplay.ini: short text", rc == 12 and rep.get("short") == "auto non riconosciuta", rep)
shutil.rmtree(root5)
# ---- thumbnails for the menu of the plugin
root6 = mini_root()
pngdir = os.path.join(root6, "stick/car-image")
os.makedirs(pngdir)
shutil.copy(OWN_BIG, os.path.join(pngdir, "a.png"))
open(os.path.join(pngdir, "rotta.png"), "wb").write(b(OWN_BIG)[:2000])
open(os.path.join(pngdir, "nota.txt"), "w").write("x")
th = os.path.join(root6, "thumbs")
rc, rep = tool(root6, "scan", "--thumbs", th, "--pngdir", pngdir)
check("thumbs: car now and the good PNG", rc == 0 and os.path.exists(os.path.join(th, "_auto.png")) and os.path.exists(os.path.join(th, "a.png")) and not os.path.exists(os.path.join(th, "rotta.png")), (rc, rep, os.listdir(th) if os.path.isdir(th) else None))
ta = Image.open(os.path.join(th, "a.png"))
check("thumb 63x54 with transparent corners", ta.size == (63, 54) and ta.convert("RGBA").getpixel((0, 0))[3] == 0, ta.size)
ts = os.path.join(th, "sel", "a.png")
check("thumb with the focus mark in sel/", os.path.exists(ts) and os.path.exists(os.path.join(th, "sel", "_auto.png")), os.listdir(th))
if os.path.exists(ts):
    t0, t1 = ta.convert("RGBA"), Image.open(ts).convert("RGBA")
    mark = t1.getpixel((3, 27))
    check("mark: dark blue-green bar at the left, nothing there without focus", t0.getpixel((3, 27))[3] == 0 and mark[3] > 240 and mark[:3] == (0, 104, 132), (t0.getpixel((3, 27)), mark))
    check("mark: the car part the same in both", t0.crop((9, 0, 63, 54)).tobytes() == t1.crop((9, 0, 63, 54)).tobytes())
Image.open(os.path.join(th, "_auto.png")).save("/tmp/cip_thumb_auto.png")
m1 = os.path.getmtime(os.path.join(th, "a.png"))
import time; time.sleep(1.1)
rc, rep = tool(root6, "scan", "--thumbs", th, "--pngdir", pngdir)
check("thumb of an unchanged PNG not made again", os.path.getmtime(os.path.join(th, "a.png")) == m1)
shutil.rmtree(root6)

# ---- two PNG (Windows program): the small pictures of the tile from the second one, all the others from the first
root7 = mini_root()
src = os.path.join(root7, "grande.png")
Image.open(OWN_BIG).convert("RGBA").resize((1200, 600), Image.LANCZOS).save(src)
w7 = os.path.join(root7, "w7")
rc, rep = tool(root7, "prepare", src, w7, "--small", OWN_SMALL)
rels = {k: v for k, v in rep.items() if k.endswith(".rel")}
smalls = [k.split(".")[0] for k, v in rels.items() if "small" in v]
others = [k.split(".")[0] for k, v in rels.items() if "small" not in v]
check("two PNG: both read", rc == 0 and rep.get("src.size") == "1200x600" and rep.get("src2.size") == "512x256", rep)
check("two PNG: the small pictures from the second (kept as it is)", smalls and all(rep.get(t + ".source") == "piccola" and rep.get(t + ".mode") == "esatta" for t in smalls), rep)
check("two PNG: the others from the first (fitted)", others and all(rep.get(t + ".source") is None and rep.get(t + ".mode") == "adattata" for t in others), rep)
check("two PNG: small picture = the second PNG pixel for pixel", all(Image.open(os.path.join(w7, t + ".png")).convert("RGBA").tobytes() == Image.open(OWN_SMALL).convert("RGBA").tobytes() for t in smalls))
bad = os.path.join(root7, "rotta.png")
open(bad, "wb").write(b(OWN_BIG)[:3000])
rc, rep = tool(root7, "prepare", src, os.path.join(root7, "w8"), "--small", bad)
check("two PNG: a broken second PNG refused at once, said which one", rc == 11 and rep.get("short", "").startswith("piccola: ") and "series" not in rep, rep)
shutil.rmtree(root7)

print(f"{N[0] - len(FAIL)}/{N[0]} passed")
sys.exit(1 if FAIL else 0)
