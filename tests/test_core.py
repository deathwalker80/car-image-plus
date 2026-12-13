#!/usr/bin/env python3
"""PC tests of core/carimg.h (through tests/test_core.c, built with ASan/UBSan):
  1. decode: every PNG variant PIL can write (grey 1/2/4/8/16, RGB 8/16, palette 1/2/4/8 with and without tRNS,
     grey+alpha 8/16, RGBA 8/16, interlaced, tRNS on grey/RGB) gives the same RGBA as PIL;
  2. real pictures: the F60 factory and custom hero pictures, decoded like PIL;
  3. damaged files (every single byte flipped in the header and IDAT area, truncations) are refused, never crash;
  4. encode: random and real pictures round-trip exactly, and zlib/PIL read our PNG with the same pixels;
  5. fit: the owner's own 512x256 picture fitted onto the factory place lands within a few pixels of where he put it.
Usage: python3 tests/test_core.py /tmp/test_core
"""
import io
import os
import random
import subprocess
import sys
import tempfile
import zlib

from PIL import Image

EXE = sys.argv[1] if len(sys.argv) > 1 else "/tmp/test_core"
TMP = tempfile.mkdtemp()
FAIL = []
N = [0]


def run(*a):
    return subprocess.run([EXE, *a], capture_output=True, text=True)


def decode(png_bytes):
    p = os.path.join(TMP, "in.png")
    o = os.path.join(TMP, "out.rgba")
    open(p, "wb").write(png_bytes)
    r = run("decode", p, o)
    if r.returncode != 0:
        return None, r.stdout.strip() + r.stderr[-300:]
    w, h = map(int, r.stdout.split())
    return Image.frombytes("RGBA", (w, h), open(o, "rb").read()), ""


def check(name, ok, info=""):
    N[0] += 1
    if not ok:
        FAIL.append(f"{name}: {info}")
        print("FAIL", name, info)


def pil_png(im, **kw):
    b = io.BytesIO()
    im.save(b, "PNG", **kw)
    return b.getvalue()


def same(a, b):
    return a.size == b.size and a.tobytes() == b.tobytes()


random.seed(1980)


def rnd_rgba(w, h, alpha=True):
    im = Image.new("RGBA", (w, h))
    px = bytes(random.getrandbits(8) for _ in range(w * h * 4))
    im.frombytes(px)
    if not alpha:
        im.putalpha(255)
    return im


# 1. variants
for (w, h) in [(1, 1), (3, 7), (17, 5), (64, 33)]:
    base = rnd_rgba(w, h)
    for mode, kw in [("L", {}), ("RGB", {}), ("RGBA", {}), ("LA", {}), ("P", {}), ("1", {}), ("I;16", {})]:
        im = base.convert(mode) if mode not in ("I;16",) else base.convert("L").convert("I").point(lambda v: v * 257).convert("I;16")
        for inter in (0, 1):
            data = pil_png(im, interlace=inter) if inter else pil_png(im)
            got, err = decode(data)
            rd = Image.open(io.BytesIO(data))
            if rd.mode in ("I;16", "I;16B", "I"):
                # PIL clips 16-bit grey when converting; the PNG rule is the high byte
                vals = list(rd.getdata())
                ref = Image.new("RGBA", rd.size)
                ref.putdata([(v >> 8, v >> 8, v >> 8, 255) for v in vals])
            else:
                ref = rd.convert("RGBA")
            check(f"{mode} {w}x{h} i{inter}", got is not None and same(got, ref), err)
    # palette with transparency, low bit depths
    for bits in (1, 2, 4, 8):
        ncol = 1 << bits
        im = base.convert("RGB").quantize(colors=ncol)
        tr = bytes(random.getrandbits(8) for _ in range(ncol))
        data = pil_png(im, transparency=tr, bits=bits)
        got, err = decode(data)
        ref = Image.open(io.BytesIO(data)).convert("RGBA")
        check(f"P{bits} tRNS {w}x{h}", got is not None and same(got, ref), err)
    # grey and RGB with a tRNS colour
    g = base.convert("L")
    data = pil_png(g, transparency=int(g.getpixel((0, 0))))
    got, err = decode(data)
    check(f"L tRNS {w}x{h}", got is not None and same(got, Image.open(io.BytesIO(data)).convert("RGBA")), err)
    c = base.convert("RGB")
    data = pil_png(c, transparency=c.getpixel((0, 0)))
    got, err = decode(data)
    check(f"RGB tRNS {w}x{h}", got is not None and same(got, Image.open(io.BytesIO(data)).convert("RGBA")), err)

# 16-bit RGB/RGBA written by hand (PIL cannot write them): compare with PIL read
def png16(w, h, ch, inter=False):
    ct = {3: 2, 4: 6}[ch]
    raw = bytearray()
    vals = []
    for y in range(h):
        raw.append(0)
        for x in range(w * ch):
            v = random.getrandbits(16)
            vals.append(v)
            raw += v.to_bytes(2, "big")
    def chunk(t, d):
        return len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    ihdr = w.to_bytes(4, "big") + h.to_bytes(4, "big") + bytes([16, ct, 0, 0, 0])
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw))) + chunk(b"IEND", b""), vals


for ch in (3, 4):
    data, vals = png16(9, 4, ch)
    got, err = decode(data)
    ok = got is not None
    if ok:
        px = got.tobytes()
        for i in range(9 * 4):
            for c in range(4):
                exp = (vals[i * ch + c] >> 8) if c < ch else 255
                if px[i * 4 + c] != exp:
                    ok = False
    check(f"16-bit ch{ch}", ok, err)

# 2. real pictures
REAL = ["/mnt/user-data/uploads/hero-f60/id6_f60_herographic.png", "/mnt/user-data/uploads/hero-f60/id6_f60_smallherographic.png",
        "/mnt/user-data/uploads/auto-hero/id6_f60_herographic.png", "/mnt/user-data/uploads/auto-hero/id6_f60_smallherographic.png",
        "/mnt/user-data/uploads/hero-f60/id6_f60phev_herographic.png"]
for p in REAL:
    data = open(p, "rb").read()
    got, err = decode(data)
    check(f"real {os.path.basename(p)}", got is not None and same(got, Image.open(p).convert("RGBA")), err)

# 3. damaged files: never a crash (ASan would print), always refused or identical pixels
data = open(REAL[1], "rb").read()
ref = Image.open(REAL[1]).convert("RGBA")
positions = list(range(0, 120)) + random.sample(range(120, len(data)), 400)
crash = 0
for pos in positions:
    d = bytearray(data)
    d[pos] ^= 0x40
    p = os.path.join(TMP, "bad.png")
    open(p, "wb").write(d)
    r = run("decode", p, os.path.join(TMP, "bad.rgba"))
    if r.returncode not in (0, 1) or "ERROR: AddressSanitizer" in r.stderr or "runtime error" in r.stderr:
        crash += 1
        print("CRASH at", pos, r.stderr[-400:])
    elif r.returncode == 0:
        w, h = map(int, r.stdout.split())
        if Image.frombytes("RGBA", (w, h), open(os.path.join(TMP, "bad.rgba"), "rb").read()).tobytes() != ref.tobytes():
            # a flipped bit in an ancillary chunk's data is caught by its CRC; a changed pixel must never pass
            crash += 1
            print("ACCEPTED a damaged picture at", pos)
check("damaged files", crash == 0, f"{crash} problems")
for cut in [10, 33, 50, 100, len(data) // 2, len(data) - 13, len(data) - 1]:
    p = os.path.join(TMP, "cut.png")
    open(p, "wb").write(data[:cut])
    r = run("decode", p, os.path.join(TMP, "cut.rgba"))
    check(f"truncated {cut}", r.returncode == 1 and "AddressSanitizer" not in r.stderr, r.stdout + r.stderr[-200:])

# 4. encode round trip
for (w, h, alpha) in [(1, 1, True), (7, 3, True), (512, 256, True), (300, 100, False)]:
    im = rnd_rgba(w, h, alpha)
    rp = os.path.join(TMP, "e.rgba")
    op = os.path.join(TMP, "e.png")
    open(rp, "wb").write(im.tobytes())
    r = run("encode", rp, str(w), str(h), op)
    ok = r.returncode == 0 and same(Image.open(op).convert("RGBA"), im)
    check(f"encode random {w}x{h}", ok, r.stdout + r.stderr[-200:])
for p in REAL:
    im = Image.open(p).convert("RGBA")
    rp = os.path.join(TMP, "e.rgba")
    op = os.path.join(TMP, "e.png")
    open(rp, "wb").write(im.tobytes())
    r = run("encode", rp, str(im.width), str(im.height), op)
    ok = r.returncode == 0 and same(Image.open(op).convert("RGBA"), im)
    sz = os.path.getsize(op) if ok else 0
    check(f"encode {os.path.basename(p)} ({sz} bytes, PIL {os.path.getsize(p)})", ok, r.stdout)
    if ok:
        print(f"  {os.path.basename(p)}: ours {sz} bytes, original {os.path.getsize(p)} bytes")

# 5. fit: owner's picture onto the factory place
for big in (True, False):
    src = REAL[2] if big else REAL[3]
    fac = REAL[0] if big else REAL[1]
    out = os.path.join(TMP, "fit.png")
    r = run("fit", src, fac, out)
    ok = r.returncode == 0
    if ok:
        fitted = Image.open(out).convert("RGBA")
        def solid(im):
            return im.split()[3].point(lambda v: 255 if v > 128 else 0).getbbox()
        fb, ob, mine = solid(Image.open(fac).convert("RGBA")), solid(fitted), solid(Image.open(src).convert("RGBA"))
        print(f"  fit {'big' if big else 'small'}: factory car {fb}, fitted car {ob}, owner's car {mine}")
        ok = abs(ob[3] - fb[3]) <= 1 and abs((ob[0] + ob[2]) - (fb[0] + fb[2])) <= 2 and ob[0] >= fb[0] - 1 and ob[2] <= fb[2] + 1 and ob[1] >= fb[1] - 1
        fitted.save(f"/tmp/fit_{'big' if big else 'small'}.png")
    check(f"fit {'big' if big else 'small'}", ok, r.stdout + r.stderr[-300:])

# opaque picture refused by fit
op = os.path.join(TMP, "opaque.png")
Image.new("RGBA", (800, 400), (200, 30, 30, 255)).save(op)
r = run("fit", op, REAL[0], os.path.join(TMP, "x.png"))
check("fit opaque refused", r.returncode == 1 and "sfondo non trasparente" in r.stdout, r.stdout)

# big picture: a car drawn on 2000x1000 transparent, fitted
big = Image.new("RGBA", (2000, 1000), (0, 0, 0, 0))
from PIL import ImageDraw
dr = ImageDraw.Draw(big)
dr.rounded_rectangle((300, 300, 1700, 800), 120, fill=(20, 40, 200, 255))
dr.ellipse((450, 700, 700, 950), fill=(10, 10, 10, 255))
dr.ellipse((1300, 700, 1550, 950), fill=(10, 10, 10, 255))
bp = os.path.join(TMP, "bigcar.png")
big.save(bp)
r = run("fit", bp, REAL[0], os.path.join(TMP, "bigfit.png"))
check("fit 2000x1000", r.returncode == 0, r.stdout + r.stderr[-300:])
if r.returncode == 0:
    Image.open(os.path.join(TMP, "bigfit.png")).save("/tmp/fit_bigcar.png")

print(f"{N[0] - len(FAIL)}/{N[0]} passed")
sys.exit(1 if FAIL else 0)
