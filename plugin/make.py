#!/usr/bin/env python3
"""
Builds the USB-stick package of Car Image Plus for the nbt-evo-apps stick (pkg.sh):
  plugin/pacchetto/CarImagePlus/              package.txt, files.sum, CarImagePlus.manifest, libCarImagePlus.so (from
                                              plugin/out, sh plugin/build.sh), carimage-tool (from tool/out, sh
                                              tool/build.sh)
  .../CarImagePlus/marche/mini|bmw/           CarImagePlus.xml, CarImagePlus_ALL_Texts.zip, CarImagePlus_ALL_Images.zip
                                              (the icon: the car silhouette of the brand drawn by the user for Velox,
                                              apps/Velox/icone/mini.png | bmw.png, made white)
  plugin/anteprime/                           previews of the pages (not installed)
The pages are native rows (text drawn by the HMI, as App da USB in the F60) and checkboxes (as the settings of Velox in
the F60); the preview page has one picture model (raImageModel, as the background of Velox and MINI Sport). Ids as
plugin/car_image_plus.cpp (kStato*, kMod*, kSel*, kAz*). Every id of the XML is used once.
Usage: python3 plugin/make.py --icone <folder with mini.png and bmw.png>    (Pillow)
"""
import argparse
import io
import os
import shutil
import sys
import zipfile
import zlib

from PIL import Image, ImageDraw, ImageFont

QUI = os.path.dirname(os.path.abspath(__file__))
RADICE = os.path.dirname(QUI)
NOME = "CarImagePlus"
TITOLO = "Car Image Plus"
PKG = os.path.join(QUI, "package.txt")
VERSIONE = dict(r.rstrip("\n").split("=", 1) for r in open(PKG, encoding="utf-8") if "=" in r)["version"]
OUT = os.path.join(QUI, "pacchetto", NOME)
ANTEPRIME = os.path.join(QUI, "anteprime")
FOCUS, CONNETTORE, ID_ICONA = 32741, 241, 71000
ZIP_MAX_BYTE = 950000

# screen 1280x480, safe area x 10-1140, y 6-420; native rows as App da USB
RX, RW, RH, RY0, RPASSO = 150, 860, 44, 74, 48
NO_OP = 59
ANTE_X, ANTE_Y, ANTE_W, ANTE_H = 150, 74, 860, 223    # preview picture (carimage-tool preview.png: 860x223), above the rows

# hmiAction id -> state
HMI_AZIONI = {5: 100, 6: 110, 7: 120, 8: 115}
# menu: 7 rows, models 441-447, selectAction 20-26; press: row 0 nothing, rows 1-5 preview, row 6 restore
MENU = dict(id=100, titolo=TITOLO, mod=441, sel=20, premi=[NO_OP, 6, 6, 6, 6, 6, 7],
            testi=[" ", " ", " ", " ", " ", " ", "Rimetti le immagini di fabbrica"])
CHECKBOX = [  # (component, raAction, raBoolModel, textIdModel, textId, text)
    (220, 40, 81, 11, 2, "Installa questa immagine"),
    (231, 41, 82, 12, 3, "Rimetti le immagini di fabbrica"),
]


def bottone(p, cid, azione, sel, mod, testo, y=None):
    p(f'          <button action="{azione}" selectAction="{sel}" id="{cid}" model="{mod}" imageModel="{mod + 100}" text="{testo}">')
    if y is None:
        p("            <properties/>")
    else:
        p("            <properties>")
        for k, v in [(9, RW), (10, RH), (20, RX), (21, y)]:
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
    for s in [20, 21, 22, 23, 24, 25, 26, 30, 31, 32, 33, 34, 40, 41, NO_OP]:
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
    for m in list(range(441, 448)) + [451, 452, 453, 461, 462]:
        p(f'      <raDataModel id="{m}"/>')
        p(f'      <raImageModel id="{m + 100}"/>')
    p("    </models>")
    p("    <events/>")
    p("    <hmiStates>")
    # 100 menu
    p(f'      <hmiState id="100" text="{TITOLO}" textModel="3">')
    p("        <properties>")
    p('          <property id="24" value="3"/>')
    p("        </properties>")
    p("        <components>")
    for r in range(7):
        bottone(p, 200 + r, MENU["premi"][r], MENU["sel"] + r, MENU["mod"] + r, MENU["testi"][r], RY0 + r * RPASSO)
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
    bottone(p, 210, NO_OP, 30, 451, " ", 306)
    bottone(p, 211, 8, 31, 452, "Installa questa immagine", 354)
    p("        </components>")
    p("      </hmiState>")
    # 115 install (a list as the settings of Velox)
    p(f'      <hmiState id="115" parentId="110" text="{TITOLO}" textModel="3">')
    p("        <components>")
    casella(p, CHECKBOX[0])
    bottone(p, 221, NO_OP, 32, 453, " ")
    p("        </components>")
    p("      </hmiState>")
    # 120 factory pictures back
    p(f'      <hmiState id="120" parentId="100" text="{TITOLO}" textModel="3">')
    p("        <components>")
    bottone(p, 230, NO_OP, 33, 461, " ")
    casella(p, CHECKBOX[1])
    bottone(p, 232, NO_OP, 34, 462, " ")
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
    """63 x 54 like the other icons of the list: the silhouette of the user (black on transparent) made white, fitted
    in 63 x 54 keeping its proportions"""
    im = Image.open(path).convert("RGBA")
    a = im.split()[3]
    im = Image.merge("RGBA", (a.point(lambda v: 255), a.point(lambda v: 255), a.point(lambda v: 255), a))
    im = im.crop(a.point(lambda v: 255 if v > 8 else 0).getbbox())
    s = min(63 / im.width, 54 / im.height)
    w, h = max(1, round(im.width * s)), max(1, round(im.height * s))
    im = im.resize((w, h), Image.LANCZOS)
    tl = Image.new("RGBA", (63, 54), (0, 0, 0, 0))
    tl.alpha_composite(im, ((63 - w) // 2, (54 - h) // 2))
    return tl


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


# ---- previews of the pages (approximate look of the ID6 list: not the fonts of the HMI) ----------------------------
def font(sz):
    for f in ["/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"]:
        if os.path.isfile(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def pagina(titolo, righe, icona_im=None, immagine=None, focus=0, marca="mini"):
    """1280x480; righe: list of (kind, text) with kind 'riga' | 'check' | 'check_on'; rows at the positions of the XML
    when a picture is on the page"""
    sfondo = (8, 10, 14) if marca == "mini" else (10, 14, 22)
    accento = (230, 230, 230) if marca == "mini" else (32, 120, 220)
    im = Image.new("RGB", (1280, 480), sfondo)
    d = ImageDraw.Draw(im)
    d.text((40, 18), titolo, font=font(30), fill=(235, 235, 235))
    if icona_im is not None:
        im.paste(icona_im, (1280 - icona_im.width - 24, 10), icona_im)
    y0 = 74
    if immagine is not None:
        im.paste(immagine.convert("RGB"), (ANTE_X, ANTE_Y))
        y0 = 306
    for i, (tipo, testo) in enumerate(righe):
        y = y0 + i * RPASSO
        if i == focus:
            d.rounded_rectangle((RX - 10, y - 2, RX + RW + 10, y + RH), 6, outline=accento, width=3)
        x = RX + 10
        if tipo.startswith("check"):
            d.rectangle((x, y + 9, x + 26, y + 35), outline=(220, 220, 220), width=2)
            if tipo == "check_on":
                d.line((x + 5, y + 22, x + 11, y + 29, x + 22, y + 13), fill=accento, width=4)
            x += 42
        d.text((x, y + 8), testo, font=font(26), fill=(225, 225, 225))
    return im


def anteprime(icone, anteprima_png):
    os.makedirs(ANTEPRIME, exist_ok=True)
    for marca in ("mini", "bmw"):
        ic = icone[marca]
        big = ic.resize((126, 108), Image.LANCZOS)
        menu = [("riga", "Auto F60: 4 immagini, tutte di fabbrica"), ("riga", "f60-nera.png"), ("riga", "f60-rossa.png"),
                ("riga", " "), ("riga", " "), ("riga", " "), ("riga", "Rimetti le immagini di fabbrica")]
        pagina(TITOLO, menu, big, focus=1, marca=marca).save(os.path.join(ANTEPRIME, f"{marca}-100-menu.png"))
        ante = Image.open(anteprima_png) if anteprima_png else Image.new("RGB", (ANTE_W, ANTE_H), (30, 30, 30))
        righe = [("riga", "f60-nera.png (1200x600): 4 pronte, adattate al posto dell'auto"),
                 ("riga", "Installa questa immagine")]
        pagina(TITOLO, righe, big, immagine=ante, focus=1, marca=marca).save(os.path.join(ANTEPRIME, f"{marca}-110-anteprima.png"))
        righe = [("check_on", "Installa questa immagine"), ("riga", "Installate 4 immagini: si vedono dal prossimo riavvio")]
        pagina(TITOLO, righe, big, focus=0, marca=marca).save(os.path.join(ANTEPRIME, f"{marca}-115-installa.png"))
        righe = [("riga", "4 immagini cambiate su 4: premi per rimettere quelle di fabbrica"),
                 ("check", "Rimetti le immagini di fabbrica"), ("riga", " ")]
        pagina(TITOLO, righe, big, focus=1, marca=marca).save(os.path.join(ANTEPRIME, f"{marca}-120-ripristino.png"))
        lista = Image.new("RGB", (640, 120), (8, 10, 14) if marca == "mini" else (10, 14, 22))
        lista.paste(ic, (24, 33), ic)
        ImageDraw.Draw(lista).text((110, 44), TITOLO, font=font(28), fill=(235, 235, 235))
        lista.save(os.path.join(ANTEPRIME, f"{marca}-voce-elenco.png"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--icone", required=True, help="folder with mini.png and bmw.png (apps/Velox/icone of nbt-velox)")
    ap.add_argument("--anteprima", help="a preview.png made by carimage-tool prepare, for the preview of page 110")
    args = ap.parse_args()
    so = os.path.join(QUI, "out", f"lib{NOME}.so")
    tool = os.path.join(RADICE, "tool", "out", "carimage-tool")
    for f, come in ((so, "sh plugin/build.sh"), (tool, "sh tool/build.sh")):
        if not os.path.isfile(f):
            sys.exit(f"ERROR: {f} missing ({come})")
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OUT)
    comuni = {f"{NOME}.manifest": manifest().encode("utf-8"), f"lib{NOME}.so": open(so, "rb").read(),
              "carimage-tool": open(tool, "rb").read()}
    icone = {}
    marche = {}
    for marca in ("mini", "bmw"):
        icone[marca] = icona(os.path.join(args.icone, f"{marca}.png"))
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
    anteprime(icone, args.anteprima)
    print(f"ok: {NOME} {VERSIONE} in {OUT}; previews in {ANTEPRIME}")


if __name__ == "__main__":
    main()
