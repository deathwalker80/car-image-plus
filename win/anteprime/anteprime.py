#!/usr/bin/env python3
"""Previews of the Car Image Plus window (Windows), drawn from the layout of UI/MainForm.cs with the colours of
UI/Theme.cs: a reconstruction, not a capture (WinForms does not run on the build machine). DejaVu Sans stands in for
Segoe UI. Pictures: the real F60 factory ones and the user's ones (auto-hero 1 kit).
Usage: python3 win/anteprime/anteprime.py   (writes 1-avvio.png, 2-preparazione.png, 3-pronte.png next to it)"""
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

QUI = os.path.dirname(os.path.abspath(__file__))
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FB = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
BACK, PANEL, FIELD, BORDER = (20, 23, 28), (28, 33, 40), (36, 42, 51), (55, 63, 75)
TEXT, DIM, ACC, GOOD = (230, 232, 235), (154, 164, 178), (45, 127, 249), (63, 185, 80)
U = "/mnt/user-data/uploads"
FAC = [f"{U}/hero-f60/id6_f60_herographic.png", f"{U}/hero-f60/id6_f60_smallherographic.png",
       f"{U}/hero-f60/id6_f60phev_herographic.png", f"{U}/hero-f60/id6_f60phev_smallherographic.png"]
# the new pictures as carimage-tool prepares them from ONE PNG (the big ones kept, the small ones made from it):
# --nuove DIR with t0-t3.png of a prepare, in the order of NOMI (default: the pictures of /tmp/mock/work)
NUOVE = os.environ.get("CIP_NUOVE", "/tmp/mock/work")
OWN = [f"{NUOVE}/{n}.png" for n in ("big", "small", "pbig", "psmall")]
# the same with two PNG (the big one 1200x600 fitted, the small one 512x256 kept): CIP_DUE, same names
DUE = os.environ.get("CIP_DUE", "/tmp/mock/w2")
OWN2 = [f"{DUE}/{n}.png" for n in ("big", "small", "pbig", "psmall")]
NOMI = ["MINI grande  512x256", "MINI piccola  512x256", "MINI grande PHEV  512x256", "MINI piccola PHEV  512x256"]
W, H = 1280, 900


def f(s, b=False):
    return ImageFont.truetype(FB if b else F, s)


def card(d, box):
    d.rounded_rectangle(box, 10, fill=PANEL, outline=BORDER)


def chip(d, x, y, t, col):
    w = int(d.textlength(t, font=f(12))) + 34
    d.rounded_rectangle((x, y, x + w, y + 26), 13, fill=PANEL, outline=BORDER)
    d.ellipse((x + 11, y + 9, x + 19, y + 17), fill=col)
    d.text((x + 26, y + 5), t, font=f(12), fill=TEXT)
    return x + w + 8


def larghezza(d, t):
    return max(120, int(d.textlength(t, font=f(13, True))) + 28)


def button(d, x, y, t, prim=False):
    w = larghezza(d, t)
    d.rounded_rectangle((x, y, x + w, y + 36), 7, fill=ACC if prim else FIELD, outline=ACC if prim else BORDER)
    d.text((x + (w - d.textlength(t, font=f(13, True))) / 2, y + 9), t, font=f(13, True), fill=(255, 255, 255) if prim else TEXT)
    return x + w + 10


def tile(im, box, png, title, sub, subc):
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = box
    ah = y1 - y0 - 50
    g = Image.new("RGB", (x1 - x0, ah))
    gd = ImageDraw.Draw(g)
    for yy in range(ah):
        t = yy / max(1, ah - 1)
        gd.line((0, yy, x1 - x0, yy), fill=tuple(int(a + (b - a) * t) for a, b in zip((18, 40, 58), (42, 72, 92))))
    m = Image.new("L", g.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, g.width - 1, g.height - 1), 8, fill=255)
    im.paste(g, (x0, y0), m)
    d.rounded_rectangle((x0, y0, x1 - 1, y0 + ah - 1), 8, outline=BORDER)
    # as UI/PicTile.cs: the car cut out of its picture, standing on a floor line at 86% with a soft shadow
    p = Image.open(png).convert("RGBA")
    p = p.crop(p.split()[3].point(lambda v: 255 if v > 16 else 0).getbbox())
    floor = int(ah * 0.86)
    s = min((g.width - 24) / p.width, (floor - 10) / p.height)
    p = p.resize((max(1, int(p.width * s)), max(1, int(p.height * s))), Image.LANCZOS)
    px = x0 + (g.width - p.width) // 2
    ombra = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(ombra).ellipse((px + p.width * 6 // 100, y0 + floor - 6, px + p.width * 94 // 100, y0 + floor + 6), fill=(0, 0, 0, 110))
    ombra = ombra.filter(ImageFilter.GaussianBlur(4))
    base = im.convert("RGBA")
    base.alpha_composite(ombra)
    riga = Image.new("RGBA", (g.width, 2), (0, 0, 0, 0))
    for xx in range(g.width):
        riga.putpixel((xx, 0), (190, 220, 235, int(90 * (1 - abs(xx - g.width / 2) / (g.width / 2)))))
        riga.putpixel((xx, 1), (190, 220, 235, int(90 * (1 - abs(xx - g.width / 2) / (g.width / 2)))))
    base.alpha_composite(riga, (x0, y0 + floor))
    base.alpha_composite(p, (px, y0 + floor - p.height))
    im.paste(base.convert("RGB"))
    d.text((x0 + 2, y0 + ah + 6), title, font=f(13, True), fill=TEXT)
    d.text((x0 + 2, y0 + ah + 26), sub, font=f(12), fill=subc)


def centrato(d, box, t):
    x0, y0, x1, y1 = box
    d.text(((x0 + x1) / 2 - d.textlength(t, font=f(13)) / 2, (y0 + y1) / 2), t, font=f(13), fill=DIM)


def shot(stato, out):
    im = Image.new("RGB", (W, H), BACK)
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, 64), fill=PANEL)
    ic = Image.open(os.path.join(QUI, "..", "CarImagePlus", "Assets", "CarImagePlus.png")).resize((46, 46), Image.LANCZOS)
    im.paste(ic, (14, 9), ic)
    d.text((68, 9), "Car Image Plus", font=f(19, True), fill=TEXT)
    d.text((70, 38), "0.1.1  by DeathWalkeR", font=f(12), fill=DIM)
    d.text((290, 24), "Immagine dell'auto nella testata NBT EVO (MINI / BMW) via cavo ENET, senza chiavetta", font=f(12), fill=DIM)
    button(d, W - 18 - larghezza(d, "English"), 15, "English")
    d.rectangle((0, 64, W, 67), fill=PANEL)
    if stato == "busy":
        d.rectangle((300, 64, 540, 67), fill=ACC)
    x = chip(d, 16, 77, "Rete: 169.254.12.7", GOOD)
    if stato == "vuoto":
        x = chip(d, x, 77, "SSH: non collegato", DIM)
        chip(d, x, 77, "Auto: non letta", DIM)
    else:
        x = chip(d, x, 77, "SSH: collegato a 169.254.199.99", GOOD)
        x = chip(d, x, 77, "Auto: F60  4 immagini, tutte di fabbrica", GOOD)
        if stato == "busy":
            chip(d, x, 77, "In corso: Preparazione delle immagini nuove (sulla testata)", ACC)
    top, bottom = 113, H - 58 - 190
    mid = (top + bottom) // 2
    card(d, (16, top, 376, mid - 6))
    card(d, (16, mid + 6, 376, bottom))
    y = top + 14
    d.text((32, y), "Testata", font=f(13, True), fill=DIM)
    y += 26
    d.text((32, y), "Indirizzo (vuoto: la cerco da solo)", font=f(12), fill=DIM)
    y += 20
    d.rectangle((32, y, 338, y + 30), fill=FIELD, outline=BORDER)
    d.text((40, y + 7), "" if stato == "vuoto" else "169.254.199.99", font=f(13), fill=TEXT)
    y += 40
    d.text((32, y), "Password SSH di root", font=f(12), fill=DIM)
    y += 20
    d.rectangle((32, y, 338, y + 30), fill=FIELD, outline=BORDER)
    d.text((40, y + 7), "••••••••", font=f(13), fill=TEXT)
    y += 40
    d.multiline_text((32, y), "Cavo ENET collegato e SSH aperto sulla testata\n(come per NBT Companion). La password non\nva mai nel log.",
                     font=f(12), fill=DIM, spacing=3)
    y = mid + 20
    d.text((32, y), "Immagine nuova", font=f(13, True), fill=DIM)
    y += 26
    due = stato == "due"
    for i, t in enumerate(["Un PNG per tutte", "Due PNG"]):     # one radio row (its own group)
        x0 = 32 if i == 0 else 32 + 18 + larghezza(d, "Un PNG per tutte") - 10
        d.ellipse((x0 + 2, y + 3, x0 + 14, y + 15), outline=TEXT)
        if (i == 1) == due:
            d.ellipse((x0 + 5, y + 6, x0 + 11, y + 12), fill=TEXT)
        d.text((x0 + 20, y), t, font=f(13), fill=TEXT)
    y += 26
    if stato == "vuoto":
        d.text((32, y), "nessun PNG scelto", font=f(13), fill=TEXT)
        y += 22
        d.text((32, y), "Piccola: fatta dallo stesso PNG", font=f(13), fill=DIM)
        y += 22
    elif due:
        d.text((32, y), "Grande: mia-f60-grande.png", font=f(13), fill=TEXT)
        y += 22
        d.text((32, y), "Piccola: mia-f60-piccola.png", font=f(13), fill=TEXT)
        y += 22
        d.text((32, y), "grande 1200x600, piccola 512x256", font=f(12), fill=DIM)
    else:
        d.text((32, y), "mia-f60-nera.png", font=f(13), fill=TEXT)
        y += 22
        d.text((32, y), "Piccola: fatta dallo stesso PNG", font=f(13), fill=DIM)
        y += 22
        if stato == "pronte":
            d.text((32, y), "512x256, sfondo trasparente", font=f(12), fill=DIM)
    y += 22
    d.text((32, y), "Come metterla", font=f(12), fill=DIM)
    y += 22
    for i, t in enumerate(["Automatica (consigliata)", "Sempre adattata al posto dell'auto", "Esatta, tenuta com'è"]):
        d.ellipse((34, y + 3, 46, y + 15), outline=TEXT)
        if i == 0:
            d.ellipse((37, y + 6, 43, y + 12), fill=TEXT)
        d.text((52, y), t, font=f(13), fill=TEXT)
        y += 24
    rx = 390
    card(d, (rx, top, W - 16, mid - 6))
    card(d, (rx, mid + 6, W - 16, bottom))
    gw = (W - 16 - rx - 32 - 3 * 14) // 4
    th = gw // 2 + 50
    if stato == "vuoto":
        d.text((rx + 16, top + 14), "Adesso nella testata", font=f(13, True), fill=DIM)
        centrato(d, (rx, top, W - 16, mid), "Collega la testata: qui compaiono le immagini dell'auto che ha adesso.")
    else:
        d.text((rx + 16, top + 14), "Adesso nella testata - auto F60  (4 immagini, 0 cambiate)", font=f(13, True), fill=DIM)
        for i in range(4):
            tile(im, (rx + 16 + i * (gw + 14), top + 40, rx + 16 + i * (gw + 14) + gw, top + 40 + th), FAC[i], NOMI[i], "di fabbrica", GOOD)
    d.text((rx + 16, mid + 20), "Nuove (preparate, non ancora installate)", font=f(13, True), fill=DIM)
    if stato == "pronte":
        for i in range(4):
            tile(im, (rx + 16 + i * (gw + 14), mid + 46, rx + 16 + i * (gw + 14) + gw, mid + 46 + th), OWN[i], NOMI[i],
                 "tenuta com'è" if i % 2 == 0 else "adattata al posto dell'auto", GOOD)
    elif due:
        for i in range(4):
            tile(im, (rx + 16 + i * (gw + 14), mid + 46, rx + 16 + i * (gw + 14) + gw, mid + 46 + th), OWN2[i], NOMI[i],
                 "adattata al posto dell'auto" if i % 2 == 0 else "tenuta com'è (PNG piccola)", GOOD)
    elif stato == "busy":
        centrato(d, (rx, mid, W - 16, bottom), "La testata sta preparando le immagini nuove...")
    else:
        centrato(d, (rx, mid, W - 16, bottom), "Scegli un PNG: la testata prepara qui le immagini nuove, senza installarle.")
    x, y = 16, bottom + 12
    for t, p in [("Collega", True), ("Rileggi l'auto", False), ("Scegli il PNG...", False), ("Scegli dalla testata...", False), ("Prepara", False), ("Installa", True),
                 ("Rimetti quelle di fabbrica", False), ("Riavvia la testata", False)]:
        x = button(d, x, y, t, p)
    card(d, (16, H - 184, W - 16, H - 14))
    d.text((32, H - 168), "Log completo", font=f(13, True), fill=DIM)
    x = W - 30
    for t in ["Pulisci finestra", "Apri copie sul PC", "Apri cartella dei log"]:
        x -= larghezza(d, t)
        button(d, x, H - 176, t)
        x -= 10
    d.rectangle((30, H - 130, W - 30, H - 28), fill=BACK, outline=BORDER)
    righe = {
        "vuoto": [("17:52:01  Car Image Plus 0.1.1 avviato. Log completo: C:\\Users\\...\\Car-Image-Plus\\logs\\car-image-plus-20261213-175201.log", TEXT)],
        "busy": [("17:53:10  ==== Preparazione delle immagini nuove (sulla testata) ====", TEXT),
                 ("17:53:10  -> /fs/sda1/opt/cip-stage/sorgente.png (122046 byte, sha256 ...)", TEXT),
                 ("17:53:11  $ on -f /net/hu-omap/ /fs/sda1/opt/cip-stage/carimage-tool prepare /fs/sda1/opt/cip-stage/sorgente.png "
                  "/var/opt/carimageplus/pc-work --mode auto --out ...", TEXT)],
        "due": [("17:55:02  PNG scelto per la vettura piccola: C:\\Users\\...\\mia-f60-piccola.png (48113 byte, sha256 ...)", TEXT),
                ("17:55:06  result=ok", GOOD), ("17:55:06  message=4 immagini pronte", TEXT),
                ("17:55:07  ESITO: Preparazione delle immagini nuove (sulla testata) - completato", TEXT)],
        "pronte": [("17:53:14  result=ok", GOOD), ("17:53:14  message=4 immagini pronte", TEXT),
                   ("17:53:15  <- /var/opt/carimageplus/pc-work/t3.png (45210 byte, sha256 ...)", TEXT),
                   ("17:53:15  ESITO: Preparazione delle immagini nuove (sulla testata) - completato", TEXT)],
    }[stato]
    for i, (t, c) in enumerate(righe):
        d.text((38, H - 124 + i * 17), t, font=f(11), fill=c)
    d.rectangle((W - 38, H - 128, W - 31, H - 30), fill=FIELD)
    d.rounded_rectangle((W - 37, H - 124, W - 32, H - 90), 3, fill=(88, 99, 115))
    im.save(os.path.join(QUI, out))


shot("vuoto", "1-avvio.png")
shot("busy", "2-preparazione.png")
shot("pronte", "3-pronte.png")
shot("due", "4-due-png.png")


def galleria(out):
    """UI/GalleryForm.cs. The F60 stands in for every car: the pictures of the others are in the head unit, not here."""
    w, h = 1080, 690
    im = Image.new("RGB", (w, h), BACK)
    d = ImageDraw.Draw(im)
    d.text((16, 14), "Clicca l'auto da usare: viene solo scelta, non installata.", font=f(13, True), fill=DIM)
    card(d, (16, 42, w - 16, h - 60))
    nomi = ["F54", "F55", "F56", "F56 BEV", "F57"]
    gap, aw, ah, n = 14, w - 64, h - 60 - 42 - 32, len(nomi)
    best, cols = 0, 1                                        # TileGrid.Arrange
    for c in range(1, n + 1):
        r = -(-n // c)
        pw = min((aw - gap * (c - 1)) // c, ((ah - gap * (r - 1)) // r - 50) * 2)
        if pw > best:
            best, cols = pw, c
    tw, th = best, best // 2 + 50
    for i, n in enumerate(nomi):
        x, y = 32 + (i % cols) * (tw + gap), 58 + (i // cols) * (th + gap)
        tile(im, (x, y, x + tw, y + th), FAC[0], n, "di fabbrica", DIM)
        if i == 4:
            ImageDraw.Draw(im).rounded_rectangle((x, y, x + tw - 1, y + th - 51), 8, outline=ACC, width=2)
    d = ImageDraw.Draw(im)
    button(d, w - 16 - larghezza(d, "Annulla"), h - 48, "Annulla")
    im.save(os.path.join(QUI, out))


galleria("5-dalla-testata.png")
