#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/g9_rating.h"

/* Host shim for g9_rating.c's file hooks. */
static FILE *rf, *rw;
int p_fopen(const char *p) { rf = fopen(p, "rb"); return rf ? 0 : -1; }
int p_fread(void *d, u32 n) { return rf ? (int)fread(d, 1, n, rf) : -1; }
void p_fclose(void) { if (rf) fclose(rf); rf = 0; }
int p_file_write(const char *p, const void *s, u32 n)
{
    FILE *f = fopen(p, "wb"); int r;
    if (!f) return -1;
    r = (int)fwrite(s, 1, n, f);
    fclose(f);
    return r;
}
int g9r_io_open_rw(const char *p) { rw = fopen(p, "r+b"); return rw ? 0 : -1; }
int g9r_io_seek(u32 off) { return rw && fseek(rw, (long)off, SEEK_SET) == 0 ? 0 : -1; }
int g9r_io_write(const void *s, u32 n) { int r = rw ? (int)fwrite(s, 1, n, rw) : -1; if (rw) fflush(rw); return r; }
void g9r_io_close(void) { if (rw) fclose(rw); rw = 0; }
void *p_memset(void *d, int c, u32 n) { return memset(d, c, n); }
void *p_memcpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
int p_recording(void) { return 0; }
int p_plain_shooting(void) { return 1; }
u32 p_ticks(void) { return 0; }
u8 p_peek8(u32 a) { (void)a; return 0; }
u32 p_peek32(u32 a) { (void)a; return 0; }
u32 g9r_last_shot_id(void) { return 0; }
int g9r_current_path(char *d, u32 c) { (void)d; (void)c; return -1; }

static void put16(u8 *p, unsigned v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }

static size_t make_jpeg(u8 *b, size_t cap)
{
    size_t n = 0, exif, tiff, exif_end, i;
    (void)cap;
    b[n++] = 0xFF; b[n++] = 0xD8;                         /* SOI */
    exif = n;
    n += 4;                                               /* APP1 marker + length */
    memcpy(b + n, "Exif\0\0", 6); n += 6;
    tiff = n;
    b[n++] = 'I'; b[n++] = 'I'; b[n++] = 42; b[n++] = 0;  /* TIFF little-endian, IFD0 @ 8 */
    b[n++] = 8; b[n++] = 0; b[n++] = 0; b[n++] = 0;
    b[n++] = 1; b[n++] = 0;                               /* one IFD0 entry: Orientation */
    b[n++] = 0x12; b[n++] = 0x01; b[n++] = 3; b[n++] = 0;
    b[n++] = 1; b[n++] = 0; b[n++] = 0; b[n++] = 0;
    b[n++] = 1; b[n++] = 0; b[n++] = 0; b[n++] = 0;
    for (i = 0; i < 4; i++) b[n++] = 0;                   /* no next IFD */
    exif_end = exif + 4096;
    while (n < exif_end) b[n++] = 0xFF;
    b[exif + 0] = 0xFF; b[exif + 1] = 0xE1;
    put16(b + exif + 2, (unsigned)(exif_end - exif - 2));
    b[n++] = 0xFF; b[n++] = 0xDA; b[n++] = 0; b[n++] = 8; /* SOS */
    for (i = 0; i < 6; i++) b[n++] = 0;
    for (i = 0; i < 64; i++) b[n++] = (u8)(i * 7 + 1);
    (void)tiff;
    return n;
}

static int has(const u8 *b, size_t n, const char *s)
{
    size_t m = strlen(s), i;
    for (i = 0; i + m <= n; i++) if (!memcmp(b + i, s, m)) return 1;
    return 0;
}

int main(void)
{
    static u8 jpeg[8192], work[G9R_WORK_MIN], read[8192];
    size_t n, rn, i;
    const char *path = "out/sim/jpgmeta_test.jpg";
    FILE *f;
    g9_meta m;
    int r;

    n = make_jpeg(jpeg, sizeof jpeg);
    f = fopen(path, "wb"); if (!f) return 2; fwrite(jpeg, 1, n, f); fclose(f);

    memset(&m, 0, sizeof m);
    strcpy(m.film, "Portrait 400 & Test");
    strcpy(m.variant, "Canon");
    strcpy(m.lut, "Kodak <2383>");
    strcpy(m.base, "V-Log L");
    strcpy(m.grain, "Standard");
    m.strength = 80; m.opacity = 65; m.film_on = m.lut_on = m.tone_on = 1;

    r = g9_meta_set(path, &m, work, sizeof work);
    if (r != 0) { printf("meta set failed: %d\n", r); return 1; }
    f = fopen(path, "rb"); if (!f) return 2; rn = fread(read, 1, sizeof read, f); fclose(f);
    if (rn != n) { printf("file length changed: %zu -> %zu\n", n, rn); return 1; }
    for (i = 0; i < 64; i++) if (read[rn - 64 + i] != jpeg[n - 64 + i]) { printf("scan data changed\n"); return 1; }
    if (!has(read, rn, "http://ns.adobe.com/xap/1.0/") ||
        !has(read, rn, "<nova:Film>Portrait 400 &amp; Test</nova:Film>") ||
        !has(read, rn, "<nova:LUT>Kodak &lt;2383&gt;</nova:LUT>") ||
        !has(read, rn, "<nova:FilmStrength>80</nova:FilmStrength>") ||
        !has(read, rn, "<nova:LUTOpacity>65</nova:LUTOpacity>") ||
        !has(read, rn, "<nova:LUTBase>V-Log L</nova:LUTBase>") ||
        !has(read, rn, "<nova:Grain>Standard</nova:Grain>") ||
        !has(read, rn, "<xmp:Rating>0</xmp:Rating>")) { printf("missing metadata fields\n"); return 1; }

    if (g9_rating_set(path, 4, work, sizeof work) != 0 || g9_rating_get(path, work, sizeof work) != 4) {
        printf("rating compatibility failed\n"); return 1;
    }
    strcpy(m.film, "Golden 200");
    r = g9_meta_set(path, &m, work, sizeof work);
    if (r != 0) { printf("meta update failed: %d\n", r); return 1; }
    f = fopen(path, "rb"); if (!f) return 2; rn = fread(read, 1, sizeof read, f); fclose(f);
    if (rn != n || !has(read, rn, "<nova:Film>Golden 200</nova:Film>") || !has(read, rn, "<xmp:Rating>4</xmp:Rating>")) {
        printf("metadata update did not preserve rating/length\n"); return 1;
    }
    printf("jpgmeta host test: PASS\n");
    return 0;
}
