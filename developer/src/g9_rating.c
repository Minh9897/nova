/* g9_rating.c -- feature 7: playback star rating (XMP xmp:Rating, written in place). See g9_rating.h.
 * Freestanding: plat.h only (+ firmware fs_* object API on the camera). No recursion, no libc, no unaligned access,
 * every offset bounds-checked, little/big endian TIFF.
 */
#include "g9_rating.h"
#ifndef G9R_HOST
#include "feat.h"
extern int ui_lut_strength;
#endif

/* ------------------------------------------------------------------ small helpers */
static u32 be16(const u8 *p) { return ((u32)p[0] << 8) | p[1]; }
static u32 t16(const u8 *p, int be) { return be ? ((u32)p[0] << 8 | p[1]) : ((u32)p[1] << 8 | p[0]); }
static u32 t32(const u8 *p, int be)
{
    return be ? ((u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3])
              : ((u32)p[3] << 24 | (u32)p[2] << 16 | (u32)p[1] << 8 | p[0]);
}
static int memeq(const u8 *a, const char *b, u32 n) { u32 i; for (i = 0; i < n; i++) if (a[i] != (u8)b[i]) return 0; return 1; }
static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
/* find needle in hay[0..n): index or -1 */
static int findstr(const u8 *h, u32 n, const char *nd)
{
    u32 m = slen(nd), i;
    if (m == 0 || n < m) return -1;
    for (i = 0; i + m <= n; i++) if (h[i] == (u8)nd[0] && memeq(h + i, nd, m)) return (int)i;
    return -1;
}

static const char XMP_NS[] = "http://ns.adobe.com/xap/1.0/";   /* + NUL = 29 bytes, APP1 identifier */
#define XMP_NS_LEN 29
static const char PK_HEAD[] =
    "<?xpacket begin='\xEF\xBB\xBF' id='W5M0MpCehiHzreSzNTczkc9d'?>\n"
    "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\" x:xmptk=\"NOVA\">\n"
    " <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
    "  <rdf:Description rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\">\n"
    "   <xmp:Rating>";
static const char PK_MID[] =
    "</xmp:Rating>\n"
    "  </rdf:Description>\n"
    " </rdf:RDF>\n"
    "</x:xmpmeta>\n";
static const char PK_TAIL[] = "<?xpacket end='w'?>";

/* ------------------------------------------------------------------ JPEG segment scan */
typedef struct {
    u32 exif, exif_end;     /* APP1 "Exif\0\0": marker offset, end (offset of next marker) */
    u32 xmp, xmp_end;       /* APP1 XMP, 0 if none */
    u32 sos;                /* offset of the SOS marker */
} jinfo;

static int jpeg_scan(const u8 *b, u32 n, jinfo *ji)
{
    u32 pos = 2, seg;
    ji->exif = ji->exif_end = ji->xmp = ji->xmp_end = ji->sos = 0;
    if (n < 4 || b[0] != 0xFF || b[1] != 0xD8) return G9R_E_FORMAT;
    for (seg = 0; seg < 64; seg++) {
        u32 m, L, end;
        if (pos + 4 > n) return G9R_E_WORK;
        if (b[pos] != 0xFF) return G9R_E_FORMAT;
        m = b[pos + 1];
        if (m == 0xFF) { pos++; continue; }                       /* fill byte */
        if (m == 0xDA) { ji->sos = pos; break; }
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD7)) { pos += 2; continue; }
        if (m == 0xD8 || m == 0xD9) return G9R_E_FORMAT;
        L = be16(b + pos + 2);
        if (L < 2) return G9R_E_FORMAT;
        end = pos + 2 + L;
        if (end > n) return G9R_E_WORK;
        if (m == 0xE1 && L >= 8 && memeq(b + pos + 4, "Exif\0\0", 6) && !ji->exif) { ji->exif = pos; ji->exif_end = end; }
        else if (m == 0xE1 && L >= 2 + XMP_NS_LEN && memeq(b + pos + 4, XMP_NS, XMP_NS_LEN) && !ji->xmp) { ji->xmp = pos; ji->xmp_end = end; }
        pos = end;
    }
    if (!ji->sos) return G9R_E_FORMAT;
    return 0;
}

/* ------------------------------------------------------------------ TIFF extent: highest byte referenced */
static u32 tsize(u32 type)
{
    switch (type) {
    case 1: case 2: case 6: case 7: return 1;
    case 3: case 8: return 2;
    case 4: case 9: case 11: case 13: return 4;
    case 5: case 10: case 12: return 8;
    }
    return 0;
}

#define MAXIFD 12
/* t = TIFF header, tlen = bytes available. Returns 0 and *ext = end of the last referenced byte. Unknown entry types,
 * references outside [0,tlen) or loops -> error: we then cannot prove the tail is free and refuse. */
static int tiff_extent(const u8 *t, u32 tlen, u32 *ext)
{
    u32 q[MAXIFD]; u8 chain[MAXIFD]; u32 nq = 0, qi, maxe = 8, toplevel = 0, i;
    int be;
    if (tlen < 8) return G9R_E_FORMAT;
    if (memeq(t, "II*\0", 4)) be = 0; else if (memeq(t, "MM\0*", 4)) be = 1; else return G9R_E_FORMAT;
    q[nq] = t32(t + 4, be); chain[nq++] = 1;
    for (qi = 0; qi < nq; qi++) {
        u32 off = q[qi], n, e, thumb_off = 0, thumb_len = 0, have_to = 0, have_tl = 0;
        for (i = 0; i < qi; i++) if (q[i] == off) return G9R_E_FORMAT;        /* loop */
        if (off < 8 || off > tlen - 2) return G9R_E_FORMAT;
        n = t16(t + off, be);
        if (n == 0 || n > 1000 || off + 2 + 12 * n + 4 > tlen) return G9R_E_FORMAT;
        if (off + 2 + 12 * n + 4 > maxe) maxe = off + 2 + 12 * n + 4;
        for (e = 0; e < n; e++) {
            const u8 *p = t + off + 2 + 12 * e;
            u32 tag = t16(p, be), type = t16(p + 2, be), cnt = t32(p + 4, be), val = t32(p + 8, be), sz = tsize(type), bytes;
            if (!sz) return G9R_E_FORMAT;
            if (cnt > tlen) return G9R_E_FORMAT;                                /* also prevents overflow below */
            bytes = sz * cnt;
            if (bytes > 4) {
                if (val > tlen || bytes > tlen - val) return G9R_E_FORMAT;
                if (val + bytes > maxe) maxe = val + bytes;
            }
            if ((tag == 0x8769 || tag == 0x8825 || tag == 0xA005) && cnt == 1 && (type == 4 || type == 13)) {
                if (nq >= MAXIFD) return G9R_E_FORMAT;
                q[nq] = val; chain[nq++] = 0;
            } else if (tag == 0x927C && bytes >= 14 && memeq(t + val, "Panasonic\0\0\0", 12)) {
                if (nq >= MAXIFD) return G9R_E_FORMAT;                        /* Panasonic maker note: offsets are TIFF-relative */
                q[nq] = val + 12; chain[nq++] = 0;
            } else if ((tag == 0x0201 || tag == 0x0111) && cnt == 1) { thumb_off = (type == 3) ? (val & 0xFFFF) : val; have_to = 1; }
            else if ((tag == 0x0202 || tag == 0x0117) && cnt == 1) { thumb_len = (type == 3) ? (val & 0xFFFF) : val; have_tl = 1; }
            else if ((tag == 0x0111 || tag == 0x0117) && cnt != 1) return G9R_E_FORMAT;   /* multi-strip: not handled */
        }
        if (have_to && have_tl) {
            if (thumb_off > tlen || thumb_len > tlen - thumb_off) return G9R_E_FORMAT;
            if (thumb_off + thumb_len > maxe) maxe = thumb_off + thumb_len;
        } else if (have_to != have_tl) return G9R_E_FORMAT;
        if (chain[qi]) {                                                     /* IFD0 -> IFD1 -> ... */
            u32 nx = t32(t + off + 2 + 12 * n, be);
            if (nx && ++toplevel < 4) { if (nq >= MAXIFD) return G9R_E_FORMAT; q[nq] = nx; chain[nq++] = 1; }
        }
    }
    *ext = maxe;
    return 0;
}

/* ------------------------------------------------------------------ rating inside an XMP segment */
/* returns index (relative to seg) of the rating digit, or -1. *val = digit value. Accepts element and attribute form. */
static int xmp_digit(const u8 *seg, u32 len, int *val)
{
    int i = findstr(seg, len, "<xmp:Rating>");
    if (i >= 0) {
        u32 d = (u32)i + 12;
        if (d + 14 <= len && seg[d] >= '0' && seg[d] <= '5' && memeq(seg + d + 1, "</xmp:Rating>", 13)) { *val = seg[d] - '0'; return (int)d; }
        return -1;
    }
    i = findstr(seg, len, "xmp:Rating=");
    if (i >= 0) {
        u32 d = (u32)i + 11;
        if (d + 3 <= len && (seg[d] == '"' || seg[d] == '\'') && seg[d + 1] >= '0' && seg[d + 1] <= '5' && seg[d + 2] == seg[d]) {
            *val = seg[d + 1] - '0'; return (int)d + 1;
        }
    }
    return -1;
}

/* read the start of the file into work. Returns bytes or <0 */
static int read_head(const char *path, u8 *work, u32 worklen)
{
    u32 n = 0; int r = 0, guard;
    if (p_fopen(path) != 0) return G9R_E_IO;
    for (guard = 0; n < worklen && guard < 4096; guard++) {   /* p_fread may return short chunks */
        r = p_fread(work + n, worklen - n);
        if (r <= 0) break;
        n += (u32)r;
    }
    p_fclose();
    return (r < 0 && n == 0) ? G9R_E_IO : (int)n;
}

int g9_rating_get(const char *path, u8 *work, u32 worklen)
{
    jinfo ji; int n, r, v = 0;
    if (!path || !work || worklen < G9R_WORK_MIN) return G9R_E_ARG;
    n = read_head(path, work, worklen); if (n < 0) return n;
    r = jpeg_scan(work, (u32)n, &ji); if (r) return r;
    if (!ji.xmp) return 0;
    return xmp_digit(work + ji.xmp, ji.xmp_end - ji.xmp, &v) >= 0 ? v : 0;
}

/* overwrite len bytes at file offset off (file must exist; never extends or truncates) */
static int patch_at(const char *path, u32 off, const u8 *src, u32 len)
{
    int r;
    if (g9r_io_open_rw(path) != 0) return G9R_E_IO;
    r = g9r_io_seek(off) == 0 ? g9r_io_write(src, len) : -1;
    g9r_io_close();
    return r == (int)len ? 0 : G9R_E_IO;
}

/* build the XMP APP1 segment of exactly total bytes into dst (total >= minimum) */
static u32 xmp_min_total(void) { return 4 + XMP_NS_LEN + slen(PK_HEAD) + 1 + slen(PK_MID) + slen(PK_TAIL); }
static void xmp_build(u8 *dst, u32 total, int stars)
{
    u32 p = 0, i, pad, L = total - 2, col = 0;
    dst[p++] = 0xFF; dst[p++] = 0xE1; dst[p++] = (u8)(L >> 8); dst[p++] = (u8)L;
    for (i = 0; i < XMP_NS_LEN; i++) dst[p++] = (u8)XMP_NS[i];             /* includes NUL */
    for (i = 0; PK_HEAD[i]; i++) dst[p++] = (u8)PK_HEAD[i];
    dst[p++] = (u8)('0' + stars);
    for (i = 0; PK_MID[i]; i++) dst[p++] = (u8)PK_MID[i];
    pad = total - p - slen(PK_TAIL);                                       /* XMP whitespace padding (spec 7.3.2) */
    for (i = 0; i < pad; i++) { dst[p++] = (col == 99 || i == pad - 1) ? '\n' : ' '; col = (col == 99) ? 0 : col + 1; }
    for (i = 0; PK_TAIL[i]; i++) dst[p++] = (u8)PK_TAIL[i];
}

/* ------------------------------------------------------------------ NOVA preset metadata (custom XMP fields) */
static const char MX_OPEN[] =
    "<?xpacket begin='\xEF\xBB\xBF' id='W5M0MpCehiHzreSzNTczkc9d'?>\n"
    "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\" x:xmptk=\"NOVA\">\n"
    " <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
    "  <rdf:Description rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\" xmlns:nova=\"https://github.com/Minh9897/nova/ns/1.0/\">\n";
static const char MX_CLOSE[] =
    "  </rdf:Description>\n"
    " </rdf:RDF>\n"
    "</x:xmpmeta>\n";
static const char MX_TAIL[] = "<?xpacket end='w'?>";

typedef struct { u8 *d; u32 p, cap; int ov; } xbuf;
static void xb_ch(xbuf *b, char c) { if (b->p < b->cap) b->d[b->p++] = (u8)c; else b->ov = 1; }
static void xb_s(xbuf *b, const char *s) { while (s && *s) xb_ch(b, *s++); }
static void xb_u(xbuf *b, int v) { char t[12]; int n = 0; if (v < 0) { xb_ch(b, '-'); v = -v; } do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) xb_ch(b, t[--n]); }
static void xb_e(xbuf *b, const char *s)
{
    for (; s && *s; s++) {
        char c = *s;
        if (c == '&') xb_s(b, "&amp;");
        else if (c == '<') xb_s(b, "&lt;");
        else if (c == '>') xb_s(b, "&gt;");
        else if (c == '"') xb_s(b, "&quot;");
        else if (c == '\'') xb_s(b, "&apos;");
        else if ((u8)c >= 0x20) xb_ch(b, c);
        else xb_ch(b, ' ');
    }
}
static void xb_tag(xbuf *b, const char *name, const char *val)
{
    xb_s(b, "   <nova:"); xb_s(b, name); xb_ch(b, '>'); xb_e(b, val); xb_s(b, "</nova:"); xb_s(b, name); xb_s(b, ">\n");
}
static void xb_tag_i(xbuf *b, const char *name, int v)
{
    xb_s(b, "   <nova:"); xb_s(b, name); xb_ch(b, '>'); xb_u(b, v); xb_s(b, "</nova:"); xb_s(b, name); xb_s(b, ">\n");
}
/* Build a complete APP1 XMP segment (marker + length + identifier + padded packet) into dst[0..total). */
static int meta_build(u8 *dst, u32 total, const g9_meta *m, int stars)
{
    xbuf b; u32 i, pad, L = total - 2, tail = slen(MX_TAIL), start = 4 + XMP_NS_LEN;
    if (total < start + tail + slen(MX_OPEN) + slen(MX_CLOSE) + 200) return 0;
    dst[0] = 0xFF; dst[1] = 0xE1; dst[2] = (u8)(L >> 8); dst[3] = (u8)L;
    for (i = 0; i < XMP_NS_LEN; i++) dst[4 + i] = (u8)XMP_NS[i];             /* includes NUL */
    b.d = dst; b.p = start; b.cap = total - tail; b.ov = 0;
    xb_s(&b, MX_OPEN);
    xb_s(&b, "   <xmp:Rating>"); xb_u(&b, stars); xb_s(&b, "</xmp:Rating>\n");
    xb_tag(&b, "Software", "NOVA");
    xb_tag(&b, "Film", m->film);
    xb_tag(&b, "FilmVariant", m->variant);
    xb_tag_i(&b, "FilmStrength", m->strength);
    xb_tag(&b, "LUT", m->lut);
    xb_tag_i(&b, "LUTOpacity", m->opacity);
    xb_tag(&b, "LUTBase", m->base);
    xb_tag(&b, "Grain", m->grain);
    xb_tag(&b, "Tone", m->tone_on ? "On" : "Off");
    xb_tag(&b, "ColourMixer", m->mixer_on ? "On" : "Off");
    xb_tag(&b, "FilmActive", m->film_on ? "On" : "Off");
    xb_tag(&b, "LUTActive", m->lut_on ? "On" : "Off");
    xb_s(&b, MX_CLOSE);
    if (b.ov || b.p > total - tail) return 0;
    pad = total - tail - b.p;
    for (i = 0; i < pad; i++) xb_ch(&b, (i % 99 == 98 || i + 1 == pad) ? '\n' : ' ');
    if (b.ov || b.p != total - tail) return 0;
    for (i = 0; i < tail; i++) dst[b.p++] = (u8)MX_TAIL[i];
    return b.p == total;
}

int g9_rating_set(const char *path, int stars, u8 *work, u32 worklen)
{
    jinfo ji; int n, r, v, d;
    u32 tiff, ext, split, total, i;
    u8 two[2];
    if (!path || !work || worklen < G9R_WORK_MIN || stars < 0 || stars > 5) return G9R_E_ARG;
    n = read_head(path, work, worklen); if (n < 0) return n;
    r = jpeg_scan(work, (u32)n, &ji); if (r) return r;

    if (ji.xmp) {                                   /* case 1: XMP present (ours or the camera's / a PC tool's) */
        d = xmp_digit(work + ji.xmp, ji.xmp_end - ji.xmp, &v);
        if (d < 0) return G9R_E_NOSLOT;
        if (v != stars) { two[0] = (u8)('0' + stars); if (patch_at(path, ji.xmp + (u32)d, two, 1)) return G9R_E_IO; }
    } else {                                        /* case 2: convert the 0xFF fill at the end of the Exif APP1 */
        if (!ji.exif) return G9R_E_FORMAT;
        tiff = ji.exif + 10;
        r = tiff_extent(work + tiff, ji.exif_end - tiff, &ext); if (r) return r;
        split = (tiff + ext + 15) & ~15u;
        if (split < tiff + ext || split + 2 > ji.exif_end) return G9R_E_NOSLOT;
        /* proven unused fill: all 0xFF. GX80 JPEGs without MPF (in-camera RAW processing) end their fixed-size Exif
         * APP1 with a stray "FF D8" in the last two bytes (seen on every such sample) -- accepted as fill too. */
        for (i = tiff + ext; i < ji.exif_end; i++)
            if (work[i] != 0xFF && !(i == ji.exif_end - 1 && work[i] == 0xD8)) return G9R_E_NOSLOT;
        total = ji.exif_end - split;
        if (total < xmp_min_total() + 16 || total > 0xFFFF + 2) return G9R_E_NOSLOT;
        if (split - ji.exif - 2 < 8) return G9R_E_NOSLOT;
        /* build the new segment in the work buffer in place of the fill (work is ours; file untouched so far) */
        xmp_build(work + split, total, stars);
        /* step 1: write the segment into the fill -- still inside the old Exif APP1, unreferenced: harmless if cut */
        if (patch_at(path, split, work + split, total)) return G9R_E_IO;
        /* step 2: verify it on the card */
        n = read_head(path, work, worklen); if (n < 0 || (u32)n < ji.exif_end) return G9R_E_VERIFY;
        if (work[split] != 0xFF || work[split + 1] != 0xE1 || !memeq(work + split + 4, XMP_NS, XMP_NS_LEN)) return G9R_E_VERIFY;
        if (be16(work + split + 2) != total - 2) return G9R_E_VERIFY;
        /* step 3: shorten the Exif APP1 (2 bytes at offset ji.exif+2, first sector of the file) -> segment becomes live */
        two[0] = (u8)((split - ji.exif - 2) >> 8); two[1] = (u8)(split - ji.exif - 2);
        if (patch_at(path, ji.exif + 2, two, 2)) return G9R_E_IO;
    }
    /* final verification by an independent re-parse */
    r = g9_rating_get(path, work, worklen);
    return r == stars ? 0 : G9R_E_VERIFY;
}

int g9_meta_set(const char *path, const g9_meta *m, u8 *work, u32 worklen)
{
    jinfo ji; int n, r, v, stars = 0;
    u32 tiff, ext, split, total, i;
    u8 two[2];
    if (!path || !m || !work || worklen < G9R_WORK_MIN) return G9R_E_ARG;
    n = read_head(path, work, worklen); if (n < 0) return n;
    r = jpeg_scan(work, (u32)n, &ji); if (r) return r;
    if (ji.xmp) {                                   /* existing XMP: only our own packet (rating/NOVA) is rewritten */
        if (findstr(work + ji.xmp, ji.xmp_end - ji.xmp, "x:xmptk=\"NOVA\"") < 0) return G9R_E_NOSLOT;
        stars = xmp_digit(work + ji.xmp, ji.xmp_end - ji.xmp, &v) >= 0 ? v : 0;
        total = ji.xmp_end - ji.xmp;
        if (!meta_build(work + ji.xmp, total, m, stars)) return G9R_E_NOSLOT;
        if (patch_at(path, ji.xmp, work + ji.xmp, total)) return G9R_E_IO;
    } else {                                        /* no XMP: turn the unused Exif APP1 fill into an XMP APP1 segment */
        if (!ji.exif) return G9R_E_FORMAT;
        tiff = ji.exif + 10;
        r = tiff_extent(work + tiff, ji.exif_end - tiff, &ext); if (r) return r;
        split = (tiff + ext + 15) & ~15u;
        if (split < tiff + ext || split + 2 > ji.exif_end) return G9R_E_NOSLOT;
        if (split - ji.exif - 2 < 8) return G9R_E_NOSLOT;
        for (i = tiff + ext; i < ji.exif_end; i++)
            if (work[i] != 0xFF && !(i == ji.exif_end - 1 && work[i] == 0xD8)) return G9R_E_NOSLOT;
        total = ji.exif_end - split;
        if (!meta_build(work + split, total, m, 0)) return G9R_E_NOSLOT;
        if (patch_at(path, split, work + split, total)) return G9R_E_IO;
        n = read_head(path, work, worklen); if (n < 0 || (u32)n < ji.exif_end) return G9R_E_VERIFY;
        if (work[split] != 0xFF || work[split + 1] != 0xE1 || !memeq(work + split + 4, XMP_NS, XMP_NS_LEN)) return G9R_E_VERIFY;
        if (be16(work + split + 2) != total - 2) return G9R_E_VERIFY;
        two[0] = (u8)((split - ji.exif - 2) >> 8); two[1] = (u8)(split - ji.exif - 2);
        if (patch_at(path, ji.exif + 2, two, 2)) return G9R_E_IO;
    }
    n = read_head(path, work, worklen); if (n < 0) return G9R_E_VERIFY;
    r = jpeg_scan(work, (u32)n, &ji); if (r) return G9R_E_VERIFY;
    if (!ji.xmp || findstr(work + ji.xmp, ji.xmp_end - ji.xmp, "nova:Film") < 0) return G9R_E_VERIFY;
    return 0;
}

int g9_rating_sidecar(const char *rawpath, int stars)
{
    char p[128]; u8 buf[512]; u32 n, i, k = 0;
    if (!rawpath || stars < 0 || stars > 5) return G9R_E_ARG;
    n = slen(rawpath);
    if (n < 5 || n >= sizeof p || rawpath[n - 4] != '.') return G9R_E_ARG;
    if (p_fopen(rawpath) != 0) return G9R_E_IO;                            /* only next to an existing RAW */
    p_fclose();
    for (i = 0; i < n - 3; i++) p[i] = rawpath[i];
    p[n - 3] = 'X'; p[n - 2] = 'M'; p[n - 1] = 'P'; p[n] = 0;
    for (i = 0; PK_HEAD[i] && k < sizeof buf; i++) buf[k++] = (u8)PK_HEAD[i];
    if (k < sizeof buf) buf[k++] = (u8)('0' + stars);
    for (i = 0; PK_MID[i] && k < sizeof buf; i++) buf[k++] = (u8)PK_MID[i];
    for (i = 0; PK_TAIL[i] && k < sizeof buf; i++) buf[k++] = (u8)PK_TAIL[i];
    return p_file_write(p, buf, k) == (int)k ? 0 : G9R_E_IO;
}

int g9_rating_dcf_path(char *dst, u32 cap, int folder, const char *suffix5, int file, const char *ext)
{
    static const char pre[] = "A:\\DCIM\\";
    u32 k = 0, i;
    if (!dst || cap < 32 || folder < 100 || folder > 999 || file < 1 || file > 9999 || !suffix5 || slen(suffix5) != 5 || !ext || slen(ext) != 3)
        return G9R_E_ARG;
    for (i = 0; pre[i]; i++) dst[k++] = pre[i];
    dst[k++] = (char)('0' + folder / 100); dst[k++] = (char)('0' + folder / 10 % 10); dst[k++] = (char)('0' + folder % 10);
    for (i = 0; i < 5; i++) dst[k++] = suffix5[i];
    dst[k++] = '\\'; dst[k++] = 'P';
    dst[k++] = (char)('0' + folder / 100); dst[k++] = (char)('0' + folder / 10 % 10); dst[k++] = (char)('0' + folder % 10);
    dst[k++] = (char)('0' + file / 1000); dst[k++] = (char)('0' + file / 100 % 10); dst[k++] = (char)('0' + file / 10 % 10); dst[k++] = (char)('0' + file % 10);
    dst[k++] = '.'; for (i = 0; i < 3; i++) dst[k++] = ext[i];
    dst[k] = 0;
    return (int)k;
}

/* ------------------------------------------------------------------ feature contract */
static g9rate_cfg g_cfg;
int  g9rate_init(void) { return 0; }
int  g9rate_apply(const g9rate_cfg *c) { if (!c) return G9R_E_ARG; g_cfg = *c; return 0; }
void g9rate_remove(void) { g_cfg.enable = 0; }

/* Busy / settle gate. NOVA's own task runs only in recording mode (map/README_AGENTS.md), so the Fn action rates
 * the LAST SHOT, never an image in playback. The last-shot id (folder<<16 | file) changes when the camera numbers a new
 * file; the JPEG may still be in the write-back pipeline for a moment, so writes are refused until the id has been
 * stable for G9R_SETTLE_MS (poll from NOVA's task). */
#define G9R_SETTLE_MS 4000u
static u32 g_last_id, g_last_change;
void g9rate_poll(void)
{
    u32 id = g9r_last_shot_id(), now = p_ticks();
    if (id != g_last_id) { g_last_id = id; g_last_change = now; }
}
int g9_rating_busy(void)
{
    if (p_recording() || !p_plain_shooting()) return 1;                    /* movie writer / menu / playback */
    g9rate_poll();
    if ((u32)(p_ticks() - g_last_change) < G9R_SETTLE_MS) return 1;         /* new file may still be written */
    return 0;
}

int g9_rating_fn(int id, int pressed, u8 *work, u32 worklen)
{
    char path[128]; int r; u32 n;
    if (!pressed) return 0;
    if (!g_cfg.enable || id < G9R_FN_FIRST || id > G9R_FN_LAST) return G9R_E_ARG;
    if (g9_rating_busy()) return -2;                                       /* G9P_ERR_STATE */
    if (g9r_current_path(path, sizeof path) < 0) return G9R_E_NOPATH;
    r = g9_rating_set(path, id - 0x40, work, worklen);
    n = slen(path);
    if (r == 0 && g_cfg.raw_sidecar && n > 4 && n < sizeof path) {
        path[n - 3] = 'R'; path[n - 2] = 'W'; path[n - 1] = '2';
        (void)g9_rating_sidecar(path, id - 0x40);                          /* ignored if no RAW */
    }
    return r;
}

/* ------------------------------------------------------------------ camera I/O: firmware file object API (v1.2) */
#ifndef G9R_HOST
typedef int       (*fs_open_t)(void *f, const char *path, int mode, int access);
typedef int       (*fs_write_t)(void *f, const void *buf, u32 len);
typedef int       (*fs_close_t)(void *f);
typedef long long (*fs_seek_t)(void *f, int unused, long long off, int whence);
#define FS_OPEN  ((fs_open_t)0x0031777dU)
#define FS_WRITE ((fs_write_t)0x003178c7U)
#define FS_SEEK  ((fs_seek_t)0x00317903U)
#define FS_CLOSE ((fs_close_t)0x0031787bU)
static u32 g_fobj[8];          /* fs_file object, 0x1c bytes (vtable 0x65ade0 set by fs_open) */
static int g_open;
int g9r_io_open_rw(const char *path)
{
    int r; extern int nova_fs_ok(void);
    if (g_open || !nova_fs_ok()) return -1;                                 /* b20: file gate (fw.c) */
    p_memset(g_fobj, 0, sizeof g_fobj);
    r = FS_OPEN(g_fobj, path, 2 /* existing, no create */, 2 /* read/write */);
    if (r != 0) return -1;
    g_open = 1; return 0;
}
int g9r_io_seek(u32 off)
{
    long long r;
    if (!g_open) return -1;
    r = FS_SEEK(g_fobj, 0, (long long)off, 0 /* SEEK_SET */);
    return (r == (long long)off) ? 0 : -1;
}
int g9r_io_write(const void *src, u32 len)
{
    int r;
    if (!g_open) return -1;
    r = FS_WRITE(g_fobj, src, len);
    return (r < 0) ? -1 : r;          /* errors are 0x8000000x (negative as int) */
}
void g9r_io_close(void) { if (g_open) { FS_CLOSE(g_fobj); g_open = 0; } }
/* Last shot (pb2 .data, v1.2): u16 file @0x03e213e0, u16 folder @0x03e213e2 -- the pair read by 0x00ed8e28 into a
 * dcf_id {u32 drive, u16 folder, u16 file} for the DCF path builder 0x00ed8dda (format "%s\\%.1s%03d%04d%s").
 * Recording-mode dump: {490, 183} = P1830490 (CERTAIN value; meaning "last numbered file" LIKELY).
 * Folder suffix "_PANA" @0x00052f20 (%.5s) and prefix @0x00052f28 (%.1s -> 'P'), EEPROM mirror 0x49000+0x9f20/0x9f28. */
u32 g9r_last_shot_id(void) { return p_peek32(0x03e213e0u); }
int g9r_path_for_id(char *dst, u32 cap, u32 id, const char *ext)
{
    char suf[6]; u32 i; int file = (int)(id & 0xFFFF), folder = (int)(id >> 16);
    for (i = 0; i < 5; i++) {
        u8 c = p_peek8(0x00052f20u + i);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return -1;
        suf[i] = (char)c;
    }
    suf[5] = 0;
    if (p_peek8(0x00052f28u) != 'P') return -1;                            /* builder assumes the 'P' prefix */
    return g9_rating_dcf_path(dst, cap, folder, suf, file, ext);
}
int g9r_current_path(char *dst, u32 cap)
{
    if (g9r_path_for_id(dst, cap, g9r_last_shot_id(), "JPG") < 0) return -1;
    if (p_fopen(dst) != 0) return -1;                                      /* RAW-only shot: no JPEG to rate */
    p_fclose();
    return 0;
}

/* Automatic preset metadata: poll the last-shot id, queue new JPEGs with a snapshot of the settings, and write
 * the XMP after the camera has stayed idle for G9M_SETTLE_MS. One queue entry is written per NOVA task tick. */
#define G9M_Q 8
#define G9M_SETTLE_MS 4000u
typedef struct { u32 id; g9_meta m; u8 active; } mq_ent;
static mq_ent mq[G9M_Q]; static int mq_n;
static u32 m_seen, m_changed; static int m_inited;
static void m_cp(char *d, const char *s)
{
    u32 i = 0;
    if (s) while (i < G9M_NAME - 1 && s[i]) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static int m_snap(g9_meta *m)
{
    p_memset(m, 0, sizeof *m);
    int f = cfg.look > 0 && cfg.look <= look_count() ? cfg.look : 0;
    int l = cfg.lut > 0 && cfg.lut <= n_luts ? cfg.lut : 0;
    int g = feat_grain_level();
    static const char *const GL[] = {"Off", "Low", "Standard", "High"};
    if (g < 0 || g > 3) g = 0;
    m->film_on = f > 0;
    m_cp(m->film, f ? look_get(f)->name : "Camera style");
    m_cp(m->variant, f && feat_film_is_lut(f) ? (cfg.film_var > 0 ? feat_film_var_name(f, cfg.film_var) : "Canonical") : "");
    m->strength = f ? cfg.look_strength : 0;
    m->lut_on = l > 0;
    if (l) { m_cp(m->lut, lut_name[l - 1]); m->opacity = ui_lut_strength; m_cp(m->base, feat_lut_is_card(l - 1) ? (feat_lut_base(l - 1) ? "V-Log L" : "Camera style") : "Rec.709"); }
    else { m_cp(m->lut, "Off"); m->opacity = 0; m_cp(m->base, "None"); }
    m_cp(m->grain, GL[g]);
    m->tone_on = (u8)tone_active();
    m->mixer_on = (u8)mixer_active();
    return f > 0 || l > 0 || m->tone_on || m->mixer_on || g > 0;
}
static void m_push(u32 id, const g9_meta *m, int active)
{
    int i;
    if ((id >> 16) < 100 || (id >> 16) > 999 || (id & 0xFFFF) == 0) return;
    if (mq_n >= G9M_Q) { for (i = 0; i + 1 < G9M_Q; i++) p_memcpy(&mq[i], &mq[i + 1], sizeof mq[i]); mq_n--; }
    mq[mq_n].id = id; p_memcpy(&mq[mq_n].m, m, sizeof *m); mq[mq_n].active = (u8)active; mq_n++;
}
void g9_meta_tick(u32 now, int menu_open)
{
    if (!m_inited) { m_seen = g9r_last_shot_id(); m_changed = now; m_inited = 1; return; }
    u32 id = g9r_last_shot_id();
    if (id != m_seen) {
        g9_meta m; int active = m_snap(&m);
        u32 oldf = m_seen & 0xFFFF, newf = id & 0xFFFF;
        if ((id >> 16) == (m_seen >> 16) && newf > oldf && newf - oldf <= G9M_Q) {
            u32 q;
            for (q = oldf + 1; q <= newf; q++) m_push((id & 0xFFFF0000u) | q, &m, active);
        } else m_push(id, &m, active);
        m_seen = id; m_changed = now;
    }
    if (mq_n <= 0 || menu_open || p_recording() || !p_plain_shooting()) return;
    if ((u32)(now - m_changed) < G9M_SETTLE_MS) return;
    if (mq[0].active) {
        extern int nova_fs_ok(void);
        char path[128]; u32 wl; u8 *work;
        if (!nova_fs_ok()) return;
        if (g9r_path_for_id(path, sizeof path, mq[0].id, "JPG") >= 0 && p_fopen(path) == 0) {
            p_fclose(); work = (u8 *)p_scratch(&wl);
            if (work && wl >= G9R_WORK_MIN) (void)g9_meta_set(path, &mq[0].m, work, wl);
        }
    }
    { int i; for (i = 0; i + 1 < mq_n; i++) p_memcpy(&mq[i], &mq[i + 1], sizeof mq[i]); mq_n--; }
}
#endif
