#!/usr/bin/env python3
"""
Previews of the pages of Car Image Plus on the iDrive, drawn over REAL screenshots of the emulated F60 (request 1935 of
the emulator: the list page 20, the preview page 10, MINI Connected 08): the background, the wave on the left, the title
bar and the clock are the HMI's own; the old rows are wiped (OpenCV inpaint; the list background is put together from pages 11 and 20, the parts
without rows of each) and the new rows drawn where the HMI draws
its rows (measured on those screenshots: rows every 71 px from y 89, text at x 192, or at x 253 after a 63x54 icon,
focus bar x 173-794, 56 px high). The font is Inter, not the font of the HMI: sizes and places are those of the HMI,
the shapes of the letters are not. The pictures (preview card, thumbnails, icons) are the real ones made by
carimage-tool and plugin/make.py.

Usage: python3 plugin/anteprime_hmi.py --schermate DIR --anteprima PREVIEW.png --miniature DIR --out DIR
  --schermate  folder with the screenshots 08-*, 10-*, 20-* of the emulator (schermate-scelte.zip of the 1935 result)
  --anteprima  a preview.png made by carimage-tool prepare
  --miniature  a thumbs folder made by carimage-tool scan --thumbs (with _auto.png and the PNG of the stick)
"""
import argparse
import glob
import os

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

QUI = os.path.dirname(os.path.abspath(__file__))
FONT = "/usr/share/fonts/opentype/inter/Inter-Regular.otf"
Y0, PASSO = 89, 71                     # centre of the text of row 0, distance between rows
X_TESTO, X_TESTO_ICONA, X_ICONA = 192, 253, 186
BARRA_X0, BARRA_X1 = 173, 794
BIANCO, NERO = (255, 255, 255), (20, 20, 20)


def font(sz=31):
    return ImageFont.truetype(FONT, sz)


def pulisci(im, riquadri, barre=()):
    """wipes the old rows: the focus bars (x0, y0, x1, y1) are filled column by column with the colours just above and
    below them (the HMI background is a smooth gradient), then the letters inside the riquadri are found (light pixels,
    grown by 3 px) and inpainted, so that the background keeps its shapes"""
    a = np.array(im.convert("RGB")).astype(np.float32)
    for x0, y0, x1, y1 in barre:
        su, giu = a[y0 - 3, x0:x1], a[y1 + 3, x0:x1]
        for y in range(y0 - 2, y1 + 3):
            t = (y - (y0 - 3)) / ((y1 + 3) - (y0 - 3))
            a[y, x0:x1] = su * (1 - t) + giu * t
    a = a.astype(np.uint8)
    m = np.zeros(a.shape[:2], np.uint8)
    for x0, y0, x1, y1 in riquadri:
        zona = a[y0:y1, x0:x1].min(axis=2) > 150
        m[y0:y1, x0:x1][zona] = 255
    m = cv2.dilate(m, np.ones((7, 7), np.uint8))
    b = cv2.inpaint(cv2.cvtColor(a, cv2.COLOR_RGB2BGR), m, 5, cv2.INPAINT_TELEA)
    return Image.fromarray(cv2.cvtColor(b, cv2.COLOR_BGR2RGB))


def riga(im, k, testo, icona=None, fuoco=False, casella=None):
    """row k of a list: focus bar (white, black text) or plain white text; optional 63x54 icon; casella: None or the
    state of a checkbox drawn before the text"""
    d = ImageDraw.Draw(im)
    cy = Y0 + PASSO * k
    if fuoco:
        d.rounded_rectangle((BARRA_X0, cy - 34, BARRA_X1, cy + 21), 3, fill=BIANCO, outline=(200, 200, 200))
    col = NERO if fuoco else BIANCO
    x = X_TESTO
    if icona is not None:
        im.paste(icona, (X_ICONA, cy - 27 - 4), icona)
        x = X_TESTO_ICONA
    if casella is not None:
        d.rectangle((x, cy - 16, x + 22, cy + 6), outline=col, width=2)
        if casella:
            d.line((x + 4, cy - 5, x + 9, cy + 1, x + 19, cy - 12), fill=col, width=3)
        x += 34
    f = font()
    # the HMI cuts a row of a list where it ends: the same here (x 790)
    while d.textlength(testo, font=f) > BARRA_X1 - 6 - x and len(testo) > 1:
        testo = testo[:-1]
    d.text((x, cy - 4), testo, font=f, fill=col, anchor="lm")


def schermata(cartella, prefisso):
    f = sorted(glob.glob(os.path.join(cartella, prefisso + "-*.png")))
    if not f:
        raise SystemExit(f"manca la schermata {prefisso}-*.png in {cartella}")
    return Image.open(f[0]).convert("RGB")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--schermate", required=True)
    ap.add_argument("--anteprima", required=True)
    ap.add_argument("--miniature", required=True)
    ap.add_argument("--out", default=os.path.join(QUI, "anteprime"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    # clean list background: page 11 (focus bar on row 0, one text row) below row 0, page 20 (text on row 0) for row 0
    sotto = pulisci(schermata(a.schermate, "11"), [(175, 120, 830, 200)])
    sopra = pulisci(schermata(a.schermate, "20"), [(175, 56, 830, 112)])
    base = sotto.copy()
    base.paste(sopra.crop((168, 50, 840, 114)), (168, 50))
    mini = lambda n: Image.open(os.path.join(a.miniature, n)).convert("RGBA")
    ripristina = Image.open(os.path.join(QUI, "anteprime", "icona-ripristina.png")).convert("RGBA")
    segno = Image.open(os.path.join(QUI, "anteprime", "segno.png")).convert("RGBA")
    vuota = Image.new("RGBA", (63, 54), (0, 0, 0, 0))

    # 100 menu: the car now, the PNG of the stick with their thumbnails (5 rows on the screen), and turned to its end
    im = base.copy()
    riga(im, 0, "F60: factory pictures", mini("_auto.png"))
    riga(im, 1, "a-mia-f60.png", mini("sel/a-mia-f60.png"), fuoco=True)
    riga(im, 2, "c-grande.png", mini("c-grande.png"))
    riga(im, 3, "rossa-nuova.png", mini("rossa-nuova.png"))
    riga(im, 4, "Pictures in the head unit", vuota)
    im.save(os.path.join(a.out, "hu-100-menu.png"))
    im = base.copy()
    riga(im, 0, "a-mia-f60.png", mini("a-mia-f60.png"))
    riga(im, 1, "c-grande.png", mini("c-grande.png"))
    riga(im, 2, "rossa-nuova.png", mini("rossa-nuova.png"))
    riga(im, 3, "Pictures in the head unit", segno, fuoco=True)
    riga(im, 4, "Put the factory ones back", ripristina)
    im.save(os.path.join(a.out, "hu-100-menu-fondo.png"))

    # 130 the pictures in the head unit. The F60 thumbnail stands in for every car: the pictures of the other cars are in
    # the head unit and not here
    im = base.copy()
    for k, n in enumerate(("F54", "F55", "F56", "F56 BEV", "F57")):
        riga(im, k, n, mini("sel/_auto.png" if k == 2 else "_auto.png"), fuoco=k == 2)
    im.save(os.path.join(a.out, "hu-130-galleria.png"))

    # 110 the chosen PNG: the preview card and two rows under it (positioned rows, the HMI draws them)
    # page 10 without the old card and rows: that part from the clean page 11 (same background, no card); the card is
    # transparent, the page shows through it
    pag = schermata(a.schermate, "10")
    pag.paste(sotto.crop((290, 116, 1100, 430)), (290, 116))
    card = Image.open(a.anteprima).convert("RGBA").resize((763, 198), Image.LANCZOS)
    pag = pag.convert("RGBA")
    pag.alpha_composite(card, (306, 114))                 # y 66 instead of 74: 8 px higher than screenshot 10
    pag = pag.convert("RGB")
    d = ImageDraw.Draw(pag)
    # the state is a label: plain text, no focus; the focus bar is on the only row, "Install this picture"
    # label at y 286 (text about 317-350 on the screen) in the cyan the HMI gives labels (emulator 2026-12-17_0930, e3-3)
    d.text((310, 333), "5 ready, some fitted", font=font(), fill=(110, 214, 232), anchor="lm")
    d.rounded_rectangle((306, 369, 1077, 415), 3, fill=BIANCO, outline=(200, 200, 200))
    d.text((310, 392), "Install this picture", font=font(), fill=NERO, anchor="lm")
    pag.save(os.path.join(a.out, "hu-110-anteprima.png"))

    # 115 install: checkbox, result, restart (list)
    im = base.copy()
    riga(im, 0, "Install this picture", casella=False)
    riga(im, 1, "5 changed: show after restart")
    riga(im, 2, "Restart iDrive", fuoco=True)
    im.save(os.path.join(a.out, "hu-115-installa.png"))

    # 120 factory pictures back: checkbox, state, result, restart after its first press (list)
    im = base.copy()
    riga(im, 0, "Put the factory pictures back", casella=False)
    riga(im, 1, "All factory (5 pictures)")
    riga(im, 2, "5 restored: show after restart")
    riga(im, 3, "Press again to restart", fuoco=True)
    im.save(os.path.join(a.out, "hu-120-ripristino.png"))

    # MINI Connected: the row of the app with the new icon (white with a dark edge), focused
    mc = schermata(a.schermate, "08")
    icona = Image.open(os.path.join(QUI, "anteprime", "icona-mini.png")).convert("RGBA")
    d = ImageDraw.Draw(mc)
    d.rectangle((182, 134, 250, 184), fill=BIANCO)
    mc.paste(icona, (186, 132), icona)
    mc.save(os.path.join(a.out, "hu-mini-connected-voce.png"))
    print("ok:", a.out)


if __name__ == "__main__":
    main()
