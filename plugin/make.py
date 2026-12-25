#!/usr/bin/env python3
"""
Builds the USB-stick package of Car Image Plus for the nbt-evo-apps stick (pkg.sh):
  plugin/pacchetto/CarImagePlus/              package.txt, files.sum, CarImagePlus.manifest, libCarImagePlus.so (from
                                              plugin/out, sh plugin/build.sh), carimage-tool (from tool/out, sh
                                              tool/build.sh)
  .../CarImagePlus/marche/mini|bmw/           CarImagePlus.xml, CarImagePlus_ALL_Texts.zip, CarImagePlus_ALL_Images.zip
                                              (the icon: MINI plugin/icone/app.png of the user, in its colours; BMW
                                              plugin/icone/bmw.png, the car silhouette the user drew for Velox, made
                                              white)
  .../CarImagePlus/ripristina(-sel).png,      icon of the restore row (plugin/icone/ripristina.png of the user) with and
  segno.png                                   without the mark of the focus; the mark alone
  plugin/anteprime/                           the icons as built (the previews of the pages: plugin/anteprime_hmi.py)
The pages are native rows (text drawn by the HMI, as App da USB in the F60) and checkboxes (as the settings of Velox in
the F60); the preview page has one picture model (raImageModel, as the background of Velox and MINI Sport). Ids as
plugin/car_image_plus.cpp (kStato*, kMod*, kSel*, kAz*). Every id of the XML is used once.
Usage: python3 plugin/make.py    (Pillow)
The menu (100), the install page (115) and the restore page (120) are lists of the iDrive (115 and 120 end with the row
"Restart iDrive", raAction 42), as the pictures in the head unit (130); the preview page (110) has the
preview card (raImageModel), a positioned label (its state) and one positioned row (install).
"""
import argparse
import io
import os
import shutil
import sys
import zipfile

from PIL import Image, ImageDraw

QUI = os.path.dirname(os.path.abspath(__file__))
RADICE = os.path.dirname(QUI)
NOME = "CarImagePlus"
TITOLO = "Car Image Plus"
PKG = os.path.join(QUI, "package.txt")
VERSIONE = dict(r.rstrip("\n").split("=", 1) for r in open(PKG, encoding="utf-8") if "=" in r)["version"]
OUT = os.path.join(QUI, "pacchetto", NOME)
ANTEPRIME = os.path.join(QUI, "anteprime")
ICONE = os.path.join(QUI, "icone")              # pictures of the user: app.png (entry of the app), ripristina.png
FOCUS, CONNETTORE, ID_ICONA = 32741, 241, 71000
ZIP_MAX_BYTE = 950000

# screen 1280x480, safe area x 10-1140, y 6-420; native rows as App da USB
RX, RW, RH = 150, 860, 44                       # positioned rows of page 110 (under the preview card)
# height of the install row: with 44 its bar was 369-414 on the screen and the text 371-420, the legs of the p cut
# (emulator, request 2026-12-22_1935); the rows of the lists have a bar of 54
RH_INSTALLA = 52
NO_OP = 59
RIAVVIA = 42                                    # raAction of the rows "Restart iDrive" (pages 115 and 120)
ALTRE = 43                                      # raAction of the last row of the gallery (page 130): the next pictures
# preview picture (carimage-tool preview.png: 860x223, transparent, its last 25 rows empty), above the rows. On the
# screen of the emulator (request 1935, screenshot 10) y 74 put its top at 122 and a row at y 306 at 320: the card
# goes up 8 (the rows stay where they were seen), so the cars end about 30 px above the text under them
ANTE_X, ANTE_Y, ANTE_W, ANTE_H = 150, 66, 860, 223
# the state of the preview (label, no focus) and the install row. Emulator, request 2026-12-17_0930 (screenshot e3-3): a
# label at y 306 draws its text at 337-370 and the bar of a row at y 354 covers 363-410, so the label was cut by the bar;
# the cars end at about 283. Label 20 up (text about 317-350), row 6 down (bar about 369-416): 19 px between them
Y_STATO, Y_INSTALLA = 286, 360

# hmiAction id -> state
HMI_AZIONI = {5: 100, 6: 110, 7: 120, 8: 115, 9: 130}
# menu: 8 rows, models 441-448, selectAction 20-27; press: row 0 nothing, rows 1-5 preview, row 6 gallery, row 7 restore
MENU = dict(id=100, titolo=TITOLO, mod=441, sel=20, premi=[NO_OP, 6, 6, 6, 6, 6, 9, 7],
            testi=[" ", " ", " ", " ", " ", " ", "Pictures in the head unit", "Put the factory ones back"])
# gallery: 8 rows, models 471-478, selectAction 50-57; press: rows 0-6 preview, row 7 the next pictures
GALLERIA = dict(mod=471, sel=50, premi=[6] * 7 + [ALTRE])
CHECKBOX = [  # (component, raAction, raBoolModel, textIdModel, textId, text)
    (220, 40, 81, 11, 2, "Install this picture"),
    (231, 41, 82, 12, 3, "Put the factory pictures back"),
]


def bottone(p, cid, azione, sel, mod, testo, y=None):
    p(f'          <button action="{azione}" selectAction="{sel}" id="{cid}" model="{mod}" imageModel="{mod + 100}" text="{testo}">')
    if y is None:
        p("            <properties/>")
    else:
        p("            <properties>")
        for k, v in [(9, RW), (10, RH_INSTALLA), (20, RX), (21, y)]:
            p(f'              <property id="{k}" value="{v}"/>')
        p("            </properties>")
    p("          </button>")


def casella(p, c):
    cid, az, mb, mt, _, _ = c
    p(f'          <checkbox action="{az}" id="{cid}" model="{mb}" text="" textModel="{mt}"/>')


def xml():
    a = []
    p = a.append
    p('<?xml version="1.0" encoding="UTF-8"?>')
    p("<pluginApps>")
    p(f'  <pluginApp applicationType="Custom" applicationWeight="200" entryButtonFocusID="{FOCUS}" insertStateID="50" text="{TITOLO}">')
    p(f"    <comment>{TITOLO} {VERSIONE} by DeathWalkeR: picture of the car from a PNG of the USB stick (carimage-tool)</comment>")
    p('    <entryButton action="5" id="1" model="3" imageModel="4">')
    p("      <properties/>")
    p("    </entryButton>")
    p("    <actions>")
    for k, v in HMI_AZIONI.items():
        p(f'      <hmiAction id="{k}" target="{v}"/>')
    for s in list(range(20, 28)) + list(range(31, 37)) + list(range(50, 58)) + [40, 41, RIAVVIA, ALTRE, NO_OP]:
        p(f'      <raAction id="{s}"/>')
    p("    </actions>")
    p("    <models>")
    p('      <textIdModel id="3" textId="1">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    p(f'      <imageIdModel id="4" imageId="{ID_ICONA}"/>')
    for _, _, mb, mt, tid, _ in CHECKBOX:
        p(f'      <raBoolModel id="{mb}"/>')
        p(f'      <textIdModel id="{mt}" textId="{tid}">')
        p("        <synonyms/>")
        p("      </textIdModel>")
    p('      <raImageModel id="71"/>')
    for m in list(range(441, 449)) + [451, 452, 453, 454, 461, 462, 463] + list(range(471, 479)):
        p(f'      <raDataModel id="{m}"/>')
        p(f'      <raImageModel id="{m + 100}"/>')
    p("    </models>")
    p("    <events/>")
    p("    <hmiStates>")
    # 100 menu: a list of the iDrive (no positions, as MINI Connected and the pages 115/120): the rows, their focus bar
    # and their icons are drawn by the HMI; the icon of a row is its raImageModel (model + 100), sent by the plugin
    p(f'      <hmiState id="100" text="{TITOLO}" textModel="3">')
    p("        <components>")
    for r in range(8):
        bottone(p, 200 + r, MENU["premi"][r], MENU["sel"] + r, MENU["mod"] + r, MENU["testi"][r])
    p("        </components>")
    p("      </hmiState>")
    # 110 preview
    p(f'      <hmiState id="110" parentId="100" text="{TITOLO}" textModel="3">')
    p("        <properties>")
    p('          <property id="24" value="3"/>')
    p("        </properties>")
    p("        <components>")
    p('          <image id="300" model="71">')
    p("            <properties>")
    for k, v in [(2, "false"), (3, "true"), (9, ANTE_W), (10, ANTE_H), (20, ANTE_X), (21, ANTE_Y)]:
        p(f'              <property id="{k}" value="{v}"/>')
    p("            </properties>")
    p("          </image>")
    # the state is a label (as MHDLive of CalgonDD): no focus on it, the focus bar is only on "Installa"
    p('          <label id="210" model="451">')
    p("            <properties>")
    for k, v in [(9, RW), (10, RH), (20, RX), (21, Y_STATO)]:
        p(f'              <property id="{k}" value="{v}"/>')
    p("            </properties>")
    p("          </label>")
    bottone(p, 211, 8, 31, 452, "Install this picture", Y_INSTALLA)
    p("        </components>")
    p("      </hmiState>")
    # 115 install (a list as the settings of Velox)
    p(f'      <hmiState id="115" parentId="110" text="{TITOLO}" textModel="3">')
    p("        <components>")
    casella(p, CHECKBOX[0])
    bottone(p, 221, NO_OP, 32, 453, " ")
    bottone(p, 222, RIAVVIA, 35, 454, "Restart iDrive")
    p("        </components>")
    p("      </hmiState>")
    # 120 factory pictures back: the checkbox first as on page 115 (with the state row first the HMI put the focus on it
    # in 2 openings out of 5, emulator 2026-12-17_0930), then the state and the result
    p(f'      <hmiState id="120" parentId="100" text="{TITOLO}" textModel="3">')
    p("        <components>")
    casella(p, CHECKBOX[1])
    bottone(p, 230, NO_OP, 33, 461, " ")
    bottone(p, 232, NO_OP, 34, 462, " ")
    bottone(p, 233, RIAVVIA, 36, 463, "Restart iDrive")
    p("        </components>")
    p("      </hmiState>")
    # 130 pictures in the head unit (a list as the menu)
    p(f'      <hmiState id="130" parentId="100" text="{TITOLO}" textModel="3">')
    p("        <components>")
    for r in range(8):
        bottone(p, 240 + r, GALLERIA["premi"][r], GALLERIA["sel"] + r, GALLERIA["mod"] + r, " ")
    p("        </components>")
    p("      </hmiState>")
    p("    </hmiStates>")
    p("  </pluginApp>")
    p("</pluginApps>")
    return "\n".join(a) + "\n"


def manifest():
    return f"""<?xml version="1.0" encoding="utf-8"?>
<plugin>
\t<name>{NOME}</name>
\t<type>App</type>
\t<file>{{pluginDir}}/{NOME}</file>
\t<config>
\t\t<autoStart>yes</autoStart>
\t\t<dependencies>
\t\t\t<pluginAppConnector>
\t\t\t\t<type>Etch</type>
\t\t\t\t<id>{CONNETTORE}</id>
\t\t\t\t<asyncCallbacks>yes</asyncCallbacks>
\t\t\t</pluginAppConnector>
\t\t</dependencies>
\t\t<parameters>
\t\t\t<DescFile>{{pluginDir}}/{NOME}.xml</DescFile>
\t\t\t<TextDBFile>{{pluginDir}}/{NOME}_ALL_Texts.zip</TextDBFile>
\t\t\t<ImageDBFile>{{pluginDir}}/{NOME}_ALL_Images.zip</ImageDBFile>
\t\t</parameters>
\t</config>
</plugin>
"""


def testi():
    nomi = {"de": "Deutsch", "en-UK": "English (UK)", "en-US": "English (US)", "es-ES": "Español", "es-US": "Español (US)",
            "fr-CA": "Français (CA)", "fr-FR": "Français", "it": "Italiano", "pt": "Português", "ru": "Русский"}
    o = io.BytesIO()
    with zipfile.ZipFile(o, "w", zipfile.ZIP_STORED) as z:
        for lingua, nome_lingua in nomi.items():
            righe = [f"100000={nome_lingua}", f"1={TITOLO}"] + [f"{tid}={t}" for *_, tid, t in CHECKBOX]
            z.writestr(f"{lingua}.txt", ("\n".join(righe) + "\n").encode("utf-8"))
    return o.getvalue()


def icona(path):
    """63 x 54 like the other icons of the list: the silhouette of the user (black on transparent) made white with a dark
    edge (white alone is not seen on the white focus bar of the list: emulator, request 1935, screenshot 08), fitted in
    63 x 54 keeping its proportions"""
    im = Image.open(path).convert("RGBA")
    a = im.split()[3]
    im = Image.merge("RGBA", (a.point(lambda v: 255), a.point(lambda v: 255), a.point(lambda v: 255), a))
    im = im.crop(a.point(lambda v: 255 if v > 8 else 0).getbbox())
    s = min(63 / im.width, 54 / im.height)
    w, h = max(1, round(im.width * s)), max(1, round(im.height * s))
    im = im.resize((w, h), Image.LANCZOS)
    from PIL import ImageFilter
    tl = Image.new("RGBA", (63, 54), (0, 0, 0, 0))
    tl.alpha_composite(im, ((63 - w) // 2, (54 - h) // 2))
    bordo = tl.split()[3].filter(ImageFilter.MaxFilter(5))
    scuro = Image.merge("RGBA", (bordo.point(lambda v: 24), bordo.point(lambda v: 36), bordo.point(lambda v: 48), bordo))
    scuro.alpha_composite(tl)
    return scuro


def segno(im=None):
    """the mark of the row with the focus, as carimage-tool draws it on the thumbnails (cit_mark): a dark blue-green bar
    with round ends at x 1-6, y 11-43 of the 63 x 54 icon, seen on the white focus bar of the list. With no icon: the
    mark alone (rows without a thumbnail)"""
    S = 8
    m = Image.new("RGBA", (63 * S, 54 * S), (0, 0, 0, 0))
    ImageDraw.Draw(m).rounded_rectangle((1 * S, 11 * S, 6 * S - 1, 43 * S - 1), radius=int(2.5 * S), fill=(0, 104, 132, 255))
    m = m.resize((63, 54), Image.LANCZOS)
    out = im.copy() if im is not None else Image.new("RGBA", (63, 54), (0, 0, 0, 0))
    out.alpha_composite(m)
    return out


def adatta(path, w, h, x0=0, larghezza=None):
    """a picture of the user in its colours (plugin/icone/), cut to what it draws (alpha over 40: the faint shadow at the
    borders of the file is left out) and fitted in a larghezza x h box at x0 of a w x h icon, centred, keeping its
    proportions"""
    im = Image.open(path).convert("RGBA")
    im = im.crop(im.split()[3].point(lambda v: 255 if v > 40 else 0).getbbox())
    bw = larghezza or w
    s = min(bw / im.width, h / im.height)
    iw, ih = max(1, round(im.width * s)), max(1, round(im.height * s))
    im = im.resize((iw, ih), Image.LANCZOS)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.alpha_composite(im, (x0 + (bw - iw) // 2, (h - ih) // 2))
    return out


def icona_ripristina():
    """63 x 54: the restore icon of the user (plugin/icone/ripristina.png) in x 10-62 as the thumbnails of the cars (the
    first columns are for the mark of the row with the focus)"""
    return adatta(os.path.join(ICONE, "ripristina.png"), 63, 54, 10, 52)


def png(im):
    o = io.BytesIO()
    im.save(o, "PNG")
    return o.getvalue()


def cksum(b):
    """POSIX cksum (CRC of the bytes and of the length), as pkg.sh checks files.sum"""
    crc = 0
    for x in b:
        crc ^= x << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    n = len(b)
    while n:
        crc ^= (n & 0xFF) << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
        n >>= 8
    return (~crc) & 0xFFFFFFFF


def main():
    argparse.ArgumentParser(description="USB-stick package of Car Image Plus (no options)").parse_args()
    so = os.path.join(QUI, "out", f"lib{NOME}.so")
    tool = os.path.join(RADICE, "tool", "out", "carimage-tool")
    for f, come in ((so, "sh plugin/build.sh"), (tool, "sh tool/build.sh")):
        if not os.path.isfile(f):
            sys.exit(f"ERROR: {f} missing ({come})")
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OUT)
    comuni = {f"{NOME}.manifest": manifest().encode("utf-8"), f"lib{NOME}.so": open(so, "rb").read(),
              "carimage-tool": open(tool, "rb").read(), "ripristina.png": png(icona_ripristina()),
              "ripristina-sel.png": png(segno(icona_ripristina())), "segno.png": png(segno())}
    icone = {}
    marche = {}
    for marca in ("mini", "bmw"):
        # MINI: the icon of the user (plugin/icone/app.png) in its colours; BMW: the white silhouette (no BMW icon yet)
        icone[marca] = adatta(os.path.join(ICONE, "app.png"), 63, 54) if marca == "mini" else icona(os.path.join(ICONE, "bmw.png"))
        zi = io.BytesIO()
        with zipfile.ZipFile(zi, "w", zipfile.ZIP_STORED) as z:
            z.writestr(f"{ID_ICONA}.png", png(icone[marca]))
        if len(zi.getvalue()) > ZIP_MAX_BYTE:
            sys.exit(f"ERROR: picture zip of {marca} over {ZIP_MAX_BYTE} bytes")
        marche[marca] = {f"{NOME}.xml": xml().encode("utf-8"), f"{NOME}_ALL_Texts.zip": testi(),
                         f"{NOME}_ALL_Images.zip": zi.getvalue()}
    righe_sum = []
    for n, b in comuni.items():
        open(os.path.join(OUT, n), "wb").write(b)
        righe_sum.append(f"{cksum(b)} {len(b)} {n}")
    for marca, files in marche.items():
        d = os.path.join(OUT, "marche", marca)
        os.makedirs(d)
        for n, b in files.items():
            open(os.path.join(d, n), "wb").write(b)
            righe_sum.append(f"{cksum(b)} {len(b)} marche/{marca}/{n}")
    shutil.copyfile(PKG, os.path.join(OUT, "package.txt"))
    open(os.path.join(OUT, "files.sum"), "w", newline="\n").write("\n".join(righe_sum) + "\n")
    for marca, ic in icone.items():
        os.makedirs(ANTEPRIME, exist_ok=True)
        ic.save(os.path.join(ANTEPRIME, f"icona-{marca}.png"))
    icona_ripristina().save(os.path.join(ANTEPRIME, "icona-ripristina.png"))
    segno(icona_ripristina()).save(os.path.join(ANTEPRIME, "icona-ripristina-sel.png"))
    segno().save(os.path.join(ANTEPRIME, "segno.png"))
    print(f"ok: {NOME} {VERSIONE} in {OUT}; icons in {ANTEPRIME} (previews of the pages: plugin/anteprime_hmi.py)")


if __name__ == "__main__":
    main()
