/* PC test of core/carimg.h: decode <png> -> raw RGBA file; encode a raw RGBA; fit. Used by tests/test_core.py.
 *   test_core decode in.png out.rgba          writes "w h" on stdout and the pixels to out.rgba
 *   test_core encode in.rgba w h out.png      the canonical PNG (checked by decoding it again)
 *   test_core fit src.png factory.png out.png  src placed like the car of factory (same size as factory)
 *   test_core info in.png                      w h depth ctype interlace
 */
#define CI_HOST
#include <stdio.h>
#include "../core/carimg.h"

static unsigned char* slurp(const char* p, unsigned* n) {
    FILE* f = fopen(p, "rb");
    long l;
    unsigned char* b;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); l = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char*)malloc((size_t)l + 1);
    if (fread(b, 1, (size_t)l, f) != (size_t)l) { fclose(f); free(b); return 0; }
    fclose(f);
    *n = (unsigned)l;
    return b;
}
static int dump(const char* p, const void* d, unsigned n) {
    FILE* f = fopen(p, "wb");
    if (!f) return 1;
    fwrite(d, 1, n, f);
    fclose(f);
    return 0;
}

int main(int argc, char** argv) {
    unsigned n;
    unsigned char* d;
    ci_img im;
    int r;
    if (argc < 3) return 2;
    if (!strcmp(argv[1], "info")) {
        ci_u32 w, h; int dep, ct, il;
        d = slurp(argv[2], &n);
        if (!d) return 3;
        r = ci_png_info(d, n, &w, &h, &dep, &ct, &il);
        printf("%d %u %u %d %d %d\n", r, w, h, dep, ct, il);
        return 0;
    }
    if (!strcmp(argv[1], "decode") && argc == 4) {
        d = slurp(argv[2], &n);
        if (!d) return 3;
        r = ci_png_decode(d, n, &im);
        if (r) { printf("ERR %d %s\n", r, ci_error_text(r)); return 1; }
        printf("%u %u\n", im.w, im.h);
        return dump(argv[3], im.px, im.w * im.h * 4);
    }
    if (!strcmp(argv[1], "encode") && argc == 6) {
        ci_u8* png; ci_u32 pn;
        d = slurp(argv[2], &n);
        if (!d) return 3;
        im.w = (ci_u32)atoi(argv[3]); im.h = (ci_u32)atoi(argv[4]); im.px = d;
        if (n != im.w * im.h * 4) return 4;
        r = ci_png_encode(&im, &png, &pn);
        if (r) { printf("ERR %d %s\n", r, ci_error_text(r)); return 1; }
        printf("%u\n", pn);
        return dump(argv[5], png, pn);
    }
    if (!strcmp(argv[1], "fit") && argc == 5) {
        ci_img src, fac, out;
        ci_box fb;
        ci_u8* png; ci_u32 pn;
        unsigned char* f;
        unsigned fn;
        d = slurp(argv[2], &n);
        f = slurp(argv[3], &fn);
        if (!d || !f) return 3;
        if ((r = ci_png_decode(d, n, &src)) || (r = ci_png_decode(f, fn, &fac))) { printf("ERR %d %s\n", r, ci_error_text(r)); return 1; }
        if (!ci_bbox(&fac, CI_SOLID, &fb)) { printf("ERR factory empty\n"); return 1; }
        r = ci_fit(&src, &fb, fac.w, fac.h, &out);
        if (r) { printf("ERR %d %s\n", r, ci_error_text(r)); return 1; }
        r = ci_png_encode(&out, &png, &pn);
        if (r) { printf("ERR %d %s\n", r, ci_error_text(r)); return 1; }
        printf("%u %u %u box %u %u %u %u\n", out.w, out.h, pn, fb.x0, fb.y0, fb.x1, fb.y1);
        return dump(argv[4], png, pn);
    }
    return 2;
}
