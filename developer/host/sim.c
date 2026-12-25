/* PC simulator for the NOVA menu: same sources as the camera build, platform layer stubbed. Writes PPM screenshots.
 * usage: sim <outdir> <script>   script = keys separated by spaces: U D L R S(et) B(ack) H(alf) X(dial) P(DISP) w(ait frames) !name (save screenshot
 * after 12 frames) @name (save now) b<n> (n frames) Q (until nothing moves) K<hex> (any key mask) t<x>,<y> (tap) d<x0>,<y0>,<x1>,<y1>[,<ms>] (drag)
 * %<n> (time n full frames, prints ms per frame)
 * touch pass: #1 / #0 draw the registered touch targets on saved screenshots (green >= 106 x 84, amber >= 60, red below) and
 * print the small ones; M1 / M0 touch / key input mode; h<x>,<y>,<ms> press and hold; p<x>,<y> press, u<x>,<y> release,
 * v<x>,<y> move (with frames in between, for scripted gestures)
 * S9 menu (pass eveS9UI): E1/E0 option on/off, V1/V0 guide line, i / e Italian / English camera language, Zt,s,r,f jump
 * (tab, sub-tab, row, focus 0 tabs 1 sub-tabs 2 list), Y<key> add a My Menu key, N end the firmware screen of a hand-over,
 * r1/r0 recording, G<item>,<page>,<state> force a native row state, W write NOVA.CFG (printed).
 * Build: cc -O2 -w -DCUBE_HOST -o host/sim host/sim.c host/nm_mock.c src/s9menu.c src/gfx.c src/menu.c src/pages.c src/feat.c
 *        src/looks.c src/assets.c src/lut3d.c src/cube.c src/opengate.c src/ui.c src/can.c src/filmdb.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/menu.h"
#include "../src/feat.h"
#include "../src/gfx.h"
#include "../src/can.h"
#include "../src/s9menu.h"                          /* S9: */
#include "../src/natmenu.h"
#include "../src/ui.h"
#include "../src/boot.h"
#include "../src/i18n.h"
void pages_lang_names(void);
extern int nm_mock_lang, nm_mock_recording; int nm_mock_native_item(void); void nm_mock_native_exit(void); void nm_mock_set_state(int i, int which, int st);
int g9p_fn_code(int code); void g9p_apply_all(void);
static const char *sim_alias(const char *n, char *buf, size_t nbuf)
{
    if (n[0] == 'a' && n[1] == ':') return n;
    if (n[0] == 'R' && n[1] >= '1' && n[1] <= '8' && !n[2]) { snprintf(buf, nbuf, "a:\\NOVAREC\\R%c.NVR", n[1]); return buf; }
    if (n[0] == 'L') { snprintf(buf, nbuf, "a:\\LUTS\\%s", n + 1); return buf; }
    snprintf(buf, nbuf, "a:\\%s", n); return buf;
}
void pages_init(void);
static unsigned char fwmem[0x1000]; static u32 bb[SCR_W * SCR_H], now_ms;
static u8 *prog; static long proglen;
void *p_memcpy(void *d, const void *s, u32 n) { return memcpy(d, s, n); }
void *p_memset(void *d, int c, u32 n) { return memset(d, c, n); }
u32 p_ticks(void) { return now_ms + 754000; }
#define SIM_FILES 48
#define SIM_FILE_MAX 65536
typedef struct { char name[64]; char data[SIM_FILE_MAX]; int len; } simfile;
static simfile simfiles[SIM_FILES]; static int sim_nfiles; static simfile *memf; static int mempos, memfail;
static int sim_fs_ok_v = 1, sim_running_v = 1, sim_arena_v = 1;
static int sim_fail_recipe[8];
static int sim_grain_set_calls, sim_grain_off_calls, sim_g9g_calls, sim_grain_lvl;
static int sim_recipe_seq;
static simfile *sim_file(const char *p) { for (int i = 0; i < sim_nfiles; i++) if (!strcmp(simfiles[i].name, p)) return &simfiles[i]; return 0; }
static simfile *sim_file_new(const char *p) { simfile *f = sim_file(p); if (f) return f; if (sim_nfiles >= SIM_FILES) return 0; f = &simfiles[sim_nfiles++]; strncpy(f->name, p, sizeof f->name - 1); f->name[sizeof f->name - 1] = 0; f->len = 0; return f; }
static void sim_file_remove_name(const char *p) { for (int i = 0; i < sim_nfiles; i++) if (!strcmp(simfiles[i].name, p)) { simfiles[i] = simfiles[--sim_nfiles]; return; } }
static int sim_load_local(const char *path, const char *simname) { FILE *f = fopen(path, "rb"); if (!f) return -1; simfile *sf = sim_file_new(simname); if (!sf) { fclose(f); return -1; } int n = (int)fread(sf->data, 1, SIM_FILE_MAX, f); fclose(f); if (n < 0) n = 0; sf->len = n; return n; }
int p_file_read(const char *p, void *d, u32 m) { simfile *f = sim_file(p); if (!f) return -1; int n = f->len < (int)m ? f->len : (int)m; if (n > 0) memcpy(d, f->data, (size_t)n); return f->len; }
static FILE *strm;
int p_fopen(const char *p) { memf = 0; memfail = 0; if (strstr(p, "NOVALUTS")) { strm = fopen(getenv("NOVALUTS") ? getenv("NOVALUTS") : "out/NOVALUTS.BIN", "rb"); return strm ? 0 : -1; } if (strstr(p, "NOVALANG")) { strm = fopen(getenv("NOVALANG") ? getenv("NOVALANG") : "out/NOVALANG.BIN", "rb"); return strm ? 0 : -1; } simfile *f = sim_file(p); if (f) { strm = 0; memf = f; mempos = 0; for (int i = 0; i < 8; i++) { char rp[24]; snprintf(rp, sizeof rp, "a:\\NOVAREC\\R%d.NVR", i + 1); if (!strcmp(p, rp) && sim_fail_recipe[i]) memfail = 1; } return 0; } return -1; }
int p_fread(void *d, u32 n) { if (memf) { if (memfail) return -1; int left = memf->len - mempos; if (left <= 0) return 0; int k = (int)n < left ? (int)n : left; memcpy(d, memf->data + mempos, (size_t)k); mempos += k; return k; } return strm ? (int)fread(d, 1, n, strm) : -1; }
void p_fclose(void) { if (memf) { memf = 0; mempos = 0; memfail = 0; return; } if (strm) fclose(strm); strm = 0; }
int p_fseek(u32 off) { if (memf) { if ((int)off > memf->len) return -1; mempos = (int)off; return 0; } return strm && !fseek(strm, (long)off, SEEK_SET) ? 0 : -1; }
int p_fsize(void) { if (memf) return memf->len; if (!strm) return -1; long c = ftell(strm); fseek(strm, 0, SEEK_END); long n = ftell(strm); fseek(strm, c, SEEK_SET); return (int)n; }
void *p_lease(u32 n) { return malloc(n); } void p_unlease(void *p) { free(p); }
int p_file_write(const char *p, const void *s, u32 l) { if (!strncmp(p, "a:\\NOVA", 7)) { simfile *f = sim_file_new(p); if (f && (int)l <= (int)sizeof f->data) { memcpy(f->data, s, l); f->len = (int)l; } } printf("write %s %u bytes\n", p, l); return (int)l; }
static u8 *mem(u32 a) { static u8 ov[0x200000]; static u32 ova[4096]; static int n; (void)ova; (void)n;
    if (prog && a >= 0x20000 && a < 0x20000 + (u32)proglen) return prog + (a - 0x20000);
    if (a >= 0x40000 && a < 0x41000) return fwmem + (a - 0x40000);
    return ov + (a & 0x1fffff); }
u8 p_peek8(u32 a) { return *mem(a); } u16 p_peek16(u32 a) { return (u16)(p_peek8(a) | p_peek8(a + 1) << 8); } u32 p_peek32(u32 a) { return p_peek16(a) | (u32)p_peek16(a + 2) << 16; }
void p_poke8(u32 a, u8 v) { *mem(a) = v; } void p_poke16(u32 a, u16 v) { p_poke8(a, (u8)v); p_poke8(a + 1, (u8)(v >> 8)); } void p_poke32(u32 a, u32 v) { p_poke16(a, (u16)v); p_poke16(a + 2, (u16)(v >> 16)); }
void p_code_patch(u32 a, const u8 *b, u32 n) { for (u32 i = 0; i < n; i++) p_poke8(a + i, b[i]); printf("patch %#x\n", a); }
u32 p_call(u32 f, u32 a, u32 b, u32 c, u32 d) { (void)a; (void)b; (void)c; (void)d; printf("call %#x\n", f); return 0; }
void p_log(const char *s) { fputs(s, stdout); }
int p_screenshot(void) { return 1; }
u32 nova_raw_keys(void) { return 0x1008; }
void p_key_inject(u32 m) { (void)m; }
void p_block_flip(int on) { (void)on; }
int p_ip_hook(int on) { return on; }
int p_file_remove(const char *p) { for (int i = 0; i < sim_nfiles; i++) if (!strcmp(simfiles[i].name, p)) { simfiles[i] = simfiles[--sim_nfiles]; break; } printf("remove %s\n", p); return 0; }
int nova_running(void) { return sim_running_v; }
void ovl_tick(u32 now) { (void)now; }
int p_ui_call(u32 f, u32 a, u32 b, u32 c, u32 d) { return (int)p_call(f, a, b, c, d) + 1; }
int p_cinelike(int on) { return on; }
int p_touch_enable(int on) { return on; }
int p_theme(int on) { return on; }
int fs_get_volume(int d, void **v) { (void)d; if (v) *v = (void *)1; return 0; }
typedef struct { const char *path; unsigned short flags, max; unsigned zero; void *cb; unsigned user; } sim_fs_spec;
static int sim_is_cub(const char *n) { int j = 0; while (j < 12 && n[j]) j++; return j >= 5 && n[j - 4] == '.' && (n[j - 3] | 32) == 'c' && (n[j - 2] | 32) == 'u' && (n[j - 1] | 32) == 'b'; }
int fs_find(void *v, void *sp, int *h, void *a, int *f, unsigned l, int *h2) {
    (void)v; (void)l; (void)h2; sim_fs_spec *s = (sim_fs_spec *)sp; int hits = 0;
    if (!s || !s->path) return 0;
    int cub_only = strstr(s->path, "*.CUB") != 0;
    int array_max = s->max;
    for (int i = 0; i < sim_nfiles; i++) {
        const char *nm = simfiles[i].name;
        if (strncmp(nm, "a:\\LUTS\\", 8) != 0) continue;
        const char *base = nm + 8;
        if (cub_only && !sim_is_cub(base)) continue;
        unsigned char ent[0x80]; memset(ent, 0, sizeof ent);
        strncpy((char *)ent, base, 12);
        ent[0x58] = 0x20; ent[0x59] = 0;
        if (s->cb) { int (*cb)(const unsigned char *, unsigned *) = (int (*)(const unsigned char *, unsigned *))s->cb; if (!cb(ent, &s->user)) break; hits++; }
        else if (hits < array_max) { memcpy((unsigned char *)a + (size_t)hits * 0x80, ent, 0x80); hits++; }
    }
    if (f) *f = hits;
    if (h) *h = 1;
    return 0;
}
int fs_find_close(int h, int h2) { (void)h; (void)h2; return 0; }
void *p_scratch(u32 *len) { static u32 b[0x10000]; *len = sizeof b; return b; }
/* pstyle.c contains ARM code: the simulator only needs the calls to exist */
static const unsigned char rom_fam0[0x13e];
int pstyle_refresh(void) { return 0; } void pstyle_restore_all_rows(void) {} void pstyle_restore_all_families(void) {}
int pstyle_rows_of_style(int s, int *r, int m) { (void)s; (void)r; (void)m; return 0; } void pstyle_row_ptrs(int r, u32 o[4]) { (void)r; o[0] = o[1] = o[2] = o[3] = 0; }
/* build 2 modules with firmware-only bodies */
int grain_set(int st, int sz) { (void)sz; sim_grain_set_calls++; sim_grain_lvl = st; return 0; } void grain_off(void) { sim_grain_off_calls++; sim_grain_lvl = 0; } u32 grain_state(void) { return sim_grain_lvl ? (0x100u | (u32)(sim_grain_lvl + 1)) : 0; }
int g9g_hook_set(int lv) { (void)lv; sim_g9g_calls++; return 0; } void g9g_hook_off(void) {}   /* G9G */
int mg_lmonod_install(void) { return 0; } void mg_lmonod_remove(void) {} void mg_grain_edit(u8 *img, u32 t, int s) { (void)img; (void)t; (void)s; }
static int c24s; int c24_set(int m) { c24s = m; return 0; } int c24_state_get(void) { return c24s; } void c24_poll(void) {} int c24_reason_get(void) { return 0; }
int c24_fix_poll(void) { return 0; } char c24_fixed[40], c24_fix_path[40]; int c24_full; int c24_fw_raw(int on, int e) { (void)on; (void)e; return 0; } int c24_fix_extra;
int nova_fs_ok(void) { return sim_fs_ok_v; } volatile u32 nova_card_events;
int g9cs_file_crc(int s, u32 *p) { (void)s; if (p) *p = 0; return 0; } int g9cs_current_crc(int w, u32 *c) { (void)w; if (c) *c = 0; return -1; } int g9cs_restore(int s, int w) { (void)s; (void)w; return 0; }
int sscan_set(u32 hz) { (void)hz; return 0; } void sscan_off(void) {} void sscan_poll(void) {} void ecm_set(int a, int b) { (void)a; (void)b; } void ecm_poll(void) {}
static int ucs; int ucam_init(void) { return 0; } int ucam_start_mjpeg(int a, u32 b) { (void)a; (void)b; ucs = 1; return 0; } int ucam_stop(void) { ucs = 0; return 0; }
int ucam_state(void) { return ucs; } u32 ucam_frames(void) { return ucs ? 1234 : 0; } int ucam_last_err(void) { return 0; } void ucam_poll(void) {} int ucam_hud_on, ucam_ui_on;
int pstyle_row_is_rom(int r) { (void)r; return 1; } int pstyle_install_curve(int r, const u8 *rec, int w) { (void)r; (void)rec; (void)w; return 0; }
const u8 *pstyle_rom_family(int f) { (void)f; return rom_fam0; } int pstyle_names_enable(int on) { return on; } int pstyle_current(void) { return 0; }
int p_plain_shooting(void) { return 1; }
static int sim_recording = 1;
int p_recording(void) { return sim_recording; }
int p_battery_bars(void) { return 2; }
void p_state_text(int w, char *d) { static const char *v[] = {"M", "1/125", "F2.8", "+0.3", "00:01:24", "09:41"}; strcpy(d, v[w]); }
int p_arena_free(void) { return sim_arena_v && !sim_recording; }
u32 p_ip_calls(void) { return 1234; }
static int overlay;
static void draw_overlay(const char *name)
{
    g_band(bb, 0, SCR_H); g_noclip(); int n = ui_hit_count(), first = 0;
    for (int i = n - 1; i >= 0; i--) if (ui_hit_get(i)->kind & HK_MODAL) { first = i; break; }
    for (int i = first; i < n; i++) { const uihit *t = ui_hit_get(i); int big = t->w >= 106 && t->h >= 84, ok = t->w >= 60 && t->h >= 60;
        if (t->w >= SCR_W - 20 && t->h >= SCR_H - 20) continue;                      /* the scrim of a sheet: not a target to size */
        if (t->kind & HK_CLIPPED) { g_rframe(t->x, t->y, t->w, t->h, 0, 1, RGB(120,120,120)); continue; }   /* a row half scrolled out */
        u32 c = big ? RGB(60,220,90) : ok ? RGB(255,190,0) : RGB(255,50,50);
        g_fill(t->x, t->y, t->w, t->h, ALPHA(c, 28)); g_rframe(t->x, t->y, t->w, t->h, 0, 1, c);
        char b[32]; snprintf(b, sizeof b, "%dx%d", t->w, t->h); g_textb(&F_XS, t->x + 3, t->y + 13, b, c, 0);
        if (!big) printf("hit-small %s id=%#x %d,%d %dx%d\n", name, t->id, t->x, t->y, t->w, t->h); }
}
static void save(const char *dir, const char *name, int over_lv)
{
    if (overlay) draw_overlay(name);
    char path[512]; snprintf(path, sizeof path, "%s/%s.ppm", dir, name); FILE *f = fopen(path, "wb"); fprintf(f, "P6 %d %d 255\n", SCR_W, SCR_H);
    for (int y = 0; y < SCR_H; y++) for (int x = 0; x < SCR_W; x++) {
        u32 c = bb[y * SCR_W + x], a = c >> 24; int r, g, b;
        /* fake live view: soft gradient scene so transparency is visible */
        int lr = 60 + x * 90 / SCR_W + y * 30 / SCR_H, lg = 90 + y * 70 / SCR_H, lb = 130 - x * 50 / SCR_W + y * 40 / SCR_H;
        if (x < 40 || x >= 680) lr = lg = lb = 0;
        if (!over_lv) lr = lg = lb = 0;
        r = (((c >> 16) & 255) * a + lr * (255 - a)) / 255; g = (((c >> 8) & 255) * a + lg * (255 - a)) / 255; b = ((c & 255) * a + lb * (255 - a)) / 255;
        fputc(r, f); fputc(g, f); fputc(b, f);
    }
    fclose(f);
}
/* same banding as the camera: 10 bands of 48 rows composed into the full image */
static u32 band[SCR_W * 48];
/* menu closed: the HUD elements as the camera composites them (ovl.c), at their default places, 4:3 picture */
static u32 spr[256 * 100];
static void blit(int x, int y, int w, int h) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { u32 c = spr[j * w + i]; if (c >> 24) bb[(y + j) * SCR_W + x + i] = c; } }
static void hline(int x0, int x1, int y, int t, u32 c) { for (int j = 0; j < t; j++) for (int x = x0; x < x1; x++) bb[(y + j) * SCR_W + x] = c; }
/* b19: feat.c asks the HUD whether it composes (the simulator's preview always does) */
#include "../src/hud.h"
static hud_stats sim_hs; int hud_installed(void) { return 1; }
const hud_stats *hud_get_stats(void) { sim_hs.presents++; return &sim_hs; }
static void hud_preview(void)
{
    char t[80]; int k = feat_chip_text(t);
    int bx = ((k & 0xff) == 5 || (k & 0xff) == 6) ? 272 : 208, by = bx == 272 ? 48 : 120;   /* b19: start-up chip at top centre */
    if (k) { g_target(spr, 0, 0, 176, 28, 176); feat_draw_chip(176, 28, t, k); blit(bx, by, 176, 28); }   /* the camera's chip slot: 176 x 28 */
    int a, b, kind = feat_guide_lines(40, 0, 680, 480, &a, &b); u32 c = feat_guide_colour();
    if (kind == 1) { hline(40, 680, a, 2, c); hline(40, 680, b, 2, c); }
    if (kind == 2) for (int y = 0; y < SCR_H; y++) { bb[y * SCR_W + a] = bb[y * SCR_W + a + 1] = c; bb[y * SCR_W + b] = bb[y * SCR_W + b + 1] = c; }
    { static const int A[6] = {0, 51, 102, 153, 204, 255}; int al = cfg.guide_dim > 0 && cfg.guide_dim <= 5 ? A[cfg.guide_dim] : 0;   /* darkening outside the frame (tiles; the camera leaves gaps at native info) */
      if (al && kind) for (int y = 0; y < SCR_H; y++) for (int x = 40; x < 680; x++) { int out = kind == 1 ? (y < a || y >= b + 2) : (x < a || x >= b + 2); if (out && !(bb[y * SCR_W + x] >> 24)) bb[y * SCR_W + x] = (u32)al << 24; } }
    if (cfg.safe == 1 || cfg.safe == 2) { int pc = cfg.safe == 1 ? 5 : 10, l = 40 + 640 * pc / 100, r = 680 - 640 * pc / 100, t = 480 * pc / 100, bo = 480 - 480 * pc / 100; u32 c2 = feat_guide_colour();
      hline(l, r, t, 3, c2); hline(l, r, bo - 3, 3, c2); for (int y = t; y < bo; y++) for (int x = 0; x < 4; x++) { bb[y * SCR_W + l + x] = c2; bb[y * SCR_W + r - 4 + x] = c2; } }
    if (cfg.rec_frame2 && p_recording()) { hline(0, SCR_W, 0, 4, RGB(235,40,40)); hline(0, SCR_W, SCR_H - 4, 4, RGB(235,40,40)); for (int y = 4; y < SCR_H - 4; y++) for (int x = 0; x < 4; x++) bb[y * SCR_W + x] = bb[y * SCR_W + SCR_W - 1 - x] = RGB(235,40,40); }
}
/* S9: stand-in for a firmware screen during a hand-over (the camera would show its own screen here) */
static void native_stub(void)
{
    int it = nm_mock_native_item(); char t[64], b[96];
    g_band(bb, 0, SCR_H); g_noclip(); g_clear(RGB(26,30,38)); nm_title(it, t, sizeof t);
    g_rframe(40, 40, 640, 400, 10, 2, RGB(120,130,150));
    snprintf(b, sizeof b, "Firmware screen: %s", t); g_textb_c(&F_LG, 360, 200, b, RGB(230,230,230), 0);
    snprintf(b, sizeof b, "fn %#x  (nm_open_native, item %d)", nm_items[it].native_fn, it); g_textb_c(&F_MD, 360, 250, b, RGB(160,170,190), 0);
    g_textb_c(&F_MD, 360, 300, "the camera owns keys and display; its exit returns to NOVA", RGB(160,170,190), 0);
}
static void frame(void)
{
    if (s9_native_poll(now_ms + 754000)) menu_open();                                  /* S9: */
    feat_tick(now_ms + 754000, menu_is_open());
    if (nm_mock_native_item() >= 0) { native_stub(); return; }                        /* S9: */
    for (int y0 = 0; y0 < SCR_H; y0 += 48) { g_band(band, y0, 48); menu_draw(); memcpy(bb + y0 * SCR_W, band, sizeof band); }
    if (!menu_is_open()) hud_preview();
}
static void sim_preload(const char *sc)
{
    size_t n = strlen(sc); char *cp = (char *)malloc(n + 1); if (!cp) return; strcpy(cp, sc);
    for (char *t = strtok(cp, " "); t; t = strtok(0, " ")) {
        if (t[0] != '$') continue;
        const char *q = t + 1;
        if (q[0] == 'l') { const char *cm = strchr(q + 1, ','); if (cm) { char nm[64]; snprintf(nm, sizeof nm, "a:\\LUTS\\%.*s", (int)(cm - (q + 1)), q + 1); sim_load_local(cm + 1, nm); } }
        else if (q[0] == 'c' && q[1]) { const char *cp = q + 1; if (*cp == ',') cp++; sim_load_local(cp, "a:\\NOVA.CFG"); }
    }
    free(cp);
}
int main(int argc, char **argv)
{
    FILE *pf = fopen("../decrypted_v12/program.plaintext.bin", "rb"); if (!pf) pf = fopen("../../decrypted_v12/program.plaintext.bin", "rb");
    if (pf) { fseek(pf, 0, SEEK_END); proglen = ftell(pf); rewind(pf); prog = malloc(proglen); if (fread(prog, 1, proglen, pf) != (size_t)proglen) return 1; fclose(pf); }
    fwmem[0x428] = 0x02; fwmem[0x429] = 0x01;
    const char *dir = argc > 1 ? argv[1] : "."; char *sc = argc > 2 ? argv[2] : "!main";
    sim_preload(sc);
    g_init(bb); feat_init(); pages_init(); can_lease(1); menu_open();
    for (char *t = strtok(sc, " "); t; t = strtok(0, " ")) {
        u32 k = 0; int frames = 6;
        if (t[0] == '$') {
            const char *q = t + 1;
            if (q[0] == 'r' && q[1] >= '1' && q[1] <= '8' && q[2] == ',') { char nm[32]; snprintf(nm, sizeof nm, "a:\\NOVAREC\\R%c.NVR", q[1]); int n = sim_load_local(q + 3, nm); nova_card_events++; if (n < 0) printf("loadfail %s\n", q + 3); continue; }
            if (q[0] == 'l') { const char *cm = strchr(q + 1, ','); if (!cm) continue; char nm[64]; snprintf(nm, sizeof nm, "a:\\LUTS\\%.*s", (int)(cm - (q + 1)), q + 1); int n = sim_load_local(cm + 1, nm); nova_card_events++; if (n < 0) printf("loadfail %s\n", cm + 1); continue; }
            if (q[0] == 'x' && q[1] >= '1' && q[1] <= '8') { char nm[32]; snprintf(nm, sizeof nm, "a:\\NOVAREC\\R%c.NVR", q[1]); sim_file_remove_name(nm); nova_card_events++; continue; }
            if (q[0] == 'y' && q[1]) { char nm[64]; snprintf(nm, sizeof nm, "a:\\LUTS\\%s", q + 1); sim_file_remove_name(nm); nova_card_events++; continue; }
            if (q[0] == 'f' && q[1] >= '1' && q[1] <= '8' && q[2] == ',') { sim_fail_recipe[q[1] - '1'] = atoi(q + 3); continue; }
            if (q[0] == 'g') { sim_fs_ok_v = atoi(q + 1); if (!sim_fs_ok_v) nova_card_events++; continue; }
            if (q[0] == 'u') { sim_running_v = atoi(q + 1); continue; }
            if (q[0] == 'a') { sim_arena_v = atoi(q + 1); continue; }
            if (q[0] == 'c' && q[1]) { const char *cp = q + 1; if (*cp == ',') cp++; sim_load_local(cp, "a:\\NOVA.CFG"); continue; }
            if (q[0] == 'h' && q[1]) { char nb[64]; const char *fn = sim_alias(q + 1, nb, sizeof nb); simfile *sf = sim_file(fn); if (!sf) { printf("file %s missing\n", fn); continue; } u32 h = 0x811c9dc5u; for (int i = 0; i < sf->len; i++) h = (h ^ (unsigned char)sf->data[i]) * 0x01000193u; printf("file %s len=%d hash=%08x\n", fn, sf->len, h); continue; }
            if (q[0] == 'i' && !q[1]) {
                printf("recipe active=%d sel=%d pstate=%d applied=%d entries=%d valid=%d msg=%s\n", feat_recipe_active(), feat_recipe_selected(), feat_recipe_preview_state(), feat_recipe_applied_slot(), feat_recipe_has_entries(), feat_recipe_valid_count(), feat_recipe_message());
                for (int i = 0; i < NOVA_RECIPES; i++) printf("rslot %d st=%d name=[%s] err=[%s] film=[%s] lut=[%s] opacity=%d base=%d look=%d var=%d strength=%d\n", i, feat_recipe_slot_status(i), feat_recipe_slot_name(i), feat_recipe_slot_error(i), feat_recipe_slot_film(i), feat_recipe_slot_lut(i), feat_recipe_slot_opacity(i), feat_recipe_slot_base(i), feat_recipe_slot_look(i), feat_recipe_slot_variant(i), feat_recipe_slot_strength(i));
                int base = cfg.lut > 0 && cfg.lut <= 340 ? feat_lut_base(cfg.lut - 1) : -1;
                printf("cfgx look=%d var=%d strength=%d lut=%d base=%d opacity=%d film_wb=%d wb=%d,%d grain=%d,%d t=%d,%d,%d,%d,%d,%d sat=%d,%d,%d,%d,%d,%d,%d,%d hue=%d,%d,%d,%d,%d,%d,%d,%d\n", cfg.look, cfg.film_var, cfg.look_strength, cfg.lut, base, ui_lut_strength, film_wb_on, wb_shift_ab, wb_shift_gm, cfg.grain, cfg.grain_type, cfg.t_contrast, cfg.t_shadows, cfg.t_highlights, cfg.t_mid, cfg.t_black, cfg.t_white, cfg.cm_s0, cfg.cm_s1, cfg.cm_s2, cfg.cm_s3, cfg.cm_s4, cfg.cm_s5, cfg.cm_s6, cfg.cm_s7, cfg.cm_h0, cfg.cm_h1, cfg.cm_h2, cfg.cm_h3, cfg.cm_h4, cfg.cm_h5, cfg.cm_h6, cfg.cm_h7);
                printf("grain calls set=%d off=%d g9g=%d lvl=%d\n", sim_grain_set_calls, sim_grain_off_calls, sim_g9g_calls, sim_grain_lvl);
                continue;
            }
            if (q[0] == 'T' && !q[1]) { static u8 hw[2187]; int on = feat_hw_table(hw); u32 h = 0x811c9dc5u; for (int i = 0; i < 2187; i++) h = (h ^ hw[i]) * 0x01000193u; printf("hw on=%d hash=%08x data=", on, h); for (int i = 0; i < 2187; i++) printf("%02x", hw[i]); printf("\n"); continue; }
            if (q[0] == 'G' && !q[1]) { g9p_apply_all(); continue; }
            if (q[0] == 'k' && (q[1] == 'A' || q[1] == 'B')) { int r = g9p_fn_code(q[1] == 'A' ? 0x63 : 0x64); printf("fncode %c result %d\n", q[1], r); continue; }
            if (q[0] == 'M' && !q[1]) { printf("menu_recipe_open result %d\n", menu_recipe_open()); continue; }
            if (q[0] == 'c' && !q[1]) { menu_open_classic(); continue; }
            if (q[0] == 's' && !q[1]) { char lb[64]; s9_test_label(lb); printf("state menu_screen=%d s9open=%d deleg=%d ov=%d ssp=%d native=%d s9state=%#x s9label=[%s]\n", menu_test_screen(), s9_test_misc(9), s9_test_misc(5), s9_test_misc(2), s9_test_misc(3), s9_test_misc(0), (unsigned)s9_state(), lb); continue; }
            if (q[0] == 'P' && !q[1]) { feat_apply_look(); printf("apply_look status=%s\n", feat_status()); continue; }
            if (q[0] == 'B' && !q[1]) { feat_boot_apply(); printf("boot_apply status=%s\n", feat_status()); continue; }
            if (q[0] == 'z' && !q[1]) { p_poke32(0x01d6dbd4u, 1); continue; }
            if (q[0] == 'o' && q[1]) { const char *cm = strchr(q + 1, ','); if (!cm) continue; char nm[64], nb[64]; size_t nl = (size_t)(cm - (q + 1)); if (nl >= sizeof nm) nl = sizeof nm - 1; memcpy(nm, q + 1, nl); nm[nl] = 0;
                const char *sfn = sim_alias(nm, nb, sizeof nb); simfile *sf = sim_file(sfn); if (!sf) { printf("dump %s missing\n", sfn); continue; } FILE *of = fopen(cm + 1, "wb"); if (!of) { printf("dump open failed %s\n", cm + 1); continue; } fwrite(sf->data, 1, (size_t)sf->len, of); fclose(of); printf("dump %s %s %d\n", sfn, cm + 1, sf->len); continue; }
            if (q[0] == 'I' && !q[1]) {
                printf("nonlook guides=%d safe=%d theme=%d touch=%d opacity=%d hud=%d splash=%d rec_frame2=%d lmonod=%d cinelike=%d live=%d texture=%d vq=%d br4k=%d open_gate=%d c24=%d sscan=%d ecm=%d alc_off=%d cam_accent=%d lang=%d guide_dim=%d guide_color=%d rec_limit_off=%d g9_fna_btn=%d g9_fna_fn=%d g9_fnb_btn=%d g9_fnb_fn=%d\n",
                    cfg.guides, cfg.safe, cfg.theme, menu_touch_on, cfg.opacity, cfg.hud, cfg.splash, cfg.rec_frame2, cfg.lmonod, cfg.cinelike, cfg.live, cfg.texture, cfg.vq, cfg.br4k, cfg.open_gate, cfg.c24, cfg.sscan, cfg.ecm, cfg.alc_off, cfg.cam_accent, cfg.lang, cfg.guide_dim, cfg.guide_color, cfg.rec_limit_off, cfg.g9_fna_btn, cfg.g9_fna_fn, cfg.g9_fnb_btn, cfg.g9_fnb_fn);
                continue;
            }
            continue;
        }
        if (t[0] == '@') { save(dir, t + 1, 1); continue; }
        if (t[0] == '#') { overlay = atoi(t + 1); continue; }
        if (t[0] == 'M') { menu_set_touch_mode(atoi(t + 1)); continue; }
        if (t[0] == 'Z' && t[1] >= 'a' && t[1] <= 'z') { if (t[1] == 'i') boot_led(NB_INIT); else if (t[1] == 'p') boot_progress(atoi(t + 2)); else if (t[1] == 'r') boot_led(NB_RUNNING); else if (t[1] == 's') cfg.splash = atoi(t + 2); else if (t[1] == 'l') { cfg.lang = atoi(t + 2); i18n_tick(); pages_lang_names(); } continue; }   /* Zl<n>: NOVA language (i18n.c LANGS[])   /* phase 3: start-up indicator */
        if (t[0] == 'h' && t[1] >= '0' && t[1] <= '9') { int x, y, ms = 600; sscanf(t + 1, "%d,%d,%d", &x, &y, &ms); menu_touch(x, y, 1); for (int i = 0; i < ms / 33; i++) { now_ms += 33; menu_tick(now_ms); frame(); } menu_touch(x, y, 2); for (int i = 0; i < 3; i++) { now_ms += 33; menu_tick(now_ms); frame(); } continue; }
        if ((t[0] == 'p' || t[0] == 'u' || t[0] == 'v') && t[1] >= '0' && t[1] <= '9') { int x, y; sscanf(t + 1, "%d,%d", &x, &y); menu_touch(x, y, t[0] == 'p' ? 1 : t[0] == 'u' ? 2 : 3); for (int i = 0; i < 2; i++) { now_ms += 16; menu_tick(now_ms); frame(); } continue; }
        /* S9: */
        if (t[0] == 'E') { s9_enabled = atoi(t + 1); continue; }
        if (t[0] == 'V') { s9_guide = atoi(t + 1); continue; }
        if (t[0] == 'i' && !t[1]) { nm_mock_lang = 5; continue; }
        if (t[0] == 'e' && !t[1]) { nm_mock_lang = 1; continue; }
        if (t[0] == 'Z') { int a = 0, b2 = 0, c = 0, f = 2; sscanf(t + 1, "%d,%d,%d,%d", &a, &b2, &c, &f); if (!menu_is_open()) menu_open(); s9_goto(a, b2, c, f); continue; }
        if (t[0] == 'Y') { s9_mymenu_add_key((u16)atoi(t + 1)); continue; }
        if (t[0] == 'N') { nm_mock_native_exit(); for (int i = 0; i < 3; i++) { now_ms += 33; menu_tick(now_ms); frame(); } continue; }
        if (t[0] == 'r' && t[1]) { nm_mock_recording = atoi(t + 1); sim_recording = nm_mock_recording; continue; }
        if (t[0] == 'c' && !t[1]) { char b[80]; int k = feat_chip_text(b); printf("chip %d %s\n", k, b); continue; }
        if (t[0] == 'f' && t[1]) { feat_fav_film_toggle(atoi(t + 1)); continue; }
        if (t[0] == 'g' && t[1]) { feat_fav_lut_toggle(atoi(t + 1) - 1); continue; }
        if (t[0] == 'I' && !t[1]) {
            printf("cfg guides=%d safe=%d look=%d strength=%d theme=%d touch=%d lmonod=%d cinelike=%d lut=%d\n", cfg.guides, cfg.safe, cfg.look, cfg.look_strength, cfg.theme, menu_touch_on, cfg.lmonod, cfg.cinelike, cfg.lut);
            printf("favfilms=%d", feat_fav_film_count()); for (int i = 0; i < feat_fav_film_count(); i++) printf(" %d", feat_fav_film_at(i));
            printf(" favluts=%d", feat_fav_lut_count()); for (int i = 0; i < feat_fav_lut_count(); i++) printf(" %d", feat_fav_lut_at(i));
            printf("\n"); continue; }
        if (t[0] == 'J' && t[1]) { char *eq = strchr(t + 1, '='); if (!eq) continue; int v = atoi(eq + 1); *eq = 0;
            if (!strcmp(t + 1, "guides")) cfg.guides = v; else if (!strcmp(t + 1, "safe")) cfg.safe = v; else if (!strcmp(t + 1, "theme")) cfg.theme = v;
            else if (!strcmp(t + 1, "look_strength")) cfg.look_strength = v; else if (!strcmp(t + 1, "look")) cfg.look = v;
            else if (!strcmp(t + 1, "touch")) menu_touch_on = v; else if (!strcmp(t + 1, "lmonod")) cfg.lmonod = v; else if (!strcmp(t + 1, "cinelike")) cfg.cinelike = v;
            else if (!strcmp(t + 1, "film_var")) cfg.film_var = v; else if (!strcmp(t + 1, "lut")) cfg.lut = v; else if (!strcmp(t + 1, "grain")) cfg.grain = v; else if (!strcmp(t + 1, "texture")) cfg.texture = v;
            else if (!strcmp(t + 1, "grain_type")) cfg.grain_type = v; else if (!strcmp(t + 1, "film_wb")) film_wb_on = v;
            else if (!strcmp(t + 1, "wb_ab")) wb_shift_ab = v; else if (!strcmp(t + 1, "wb_gm")) wb_shift_gm = v;
            else if (!strcmp(t + 1, "g9_fna_btn")) cfg.g9_fna_btn = v; else if (!strcmp(t + 1, "g9_fna_fn")) cfg.g9_fna_fn = v;
            else if (!strcmp(t + 1, "g9_fnb_btn")) cfg.g9_fnb_btn = v; else if (!strcmp(t + 1, "g9_fnb_fn")) cfg.g9_fnb_fn = v;
            else if (!strcmp(t + 1, "t_contrast")) cfg.t_contrast = v; else if (!strcmp(t + 1, "t_shadows")) cfg.t_shadows = v;
            else if (!strcmp(t + 1, "t_highlights")) cfg.t_highlights = v; else if (!strcmp(t + 1, "t_mid")) cfg.t_mid = v;
            else if (!strcmp(t + 1, "t_black")) cfg.t_black = v; else if (!strcmp(t + 1, "t_white")) cfg.t_white = v;
            else if (!strcmp(t + 1, "cm_s0")) cfg.cm_s0 = v; else if (!strcmp(t + 1, "cm_s1")) cfg.cm_s1 = v; else if (!strcmp(t + 1, "cm_s2")) cfg.cm_s2 = v; else if (!strcmp(t + 1, "cm_s3")) cfg.cm_s3 = v;
            else if (!strcmp(t + 1, "cm_s4")) cfg.cm_s4 = v; else if (!strcmp(t + 1, "cm_s5")) cfg.cm_s5 = v; else if (!strcmp(t + 1, "cm_s6")) cfg.cm_s6 = v; else if (!strcmp(t + 1, "cm_s7")) cfg.cm_s7 = v;
            else if (!strcmp(t + 1, "cm_h0")) cfg.cm_h0 = v; else if (!strcmp(t + 1, "cm_h1")) cfg.cm_h1 = v; else if (!strcmp(t + 1, "cm_h2")) cfg.cm_h2 = v; else if (!strcmp(t + 1, "cm_h3")) cfg.cm_h3 = v;
            else if (!strcmp(t + 1, "cm_h4")) cfg.cm_h4 = v; else if (!strcmp(t + 1, "cm_h5")) cfg.cm_h5 = v; else if (!strcmp(t + 1, "cm_h6")) cfg.cm_h6 = v; else if (!strcmp(t + 1, "cm_h7")) cfg.cm_h7 = v;
            continue; }
        if (t[0] == 'G') { int a, b2, c; if (sscanf(t + 1, "%d,%d,%d", &a, &b2, &c) == 3) nm_mock_set_state(a, b2, c); continue; }
        if (t[0] == 'W') { feat_save(); continue; }
        if (t[0] == 'Q') { for (int i = 0; i < 120 && (i < 2 || menu_animating()); i++) { now_ms += 33; menu_tick(now_ms); frame(); } continue; }
        if (t[0] == 'a' && !t[1]) { printf("anim=%d\n", menu_animating()); continue; }
        if (t[0] == '%') { int n = atoi(t + 1); clock_t c0 = clock(); for (int i = 0; i < n; i++) { menu_tick(now_ms); frame(); } double ms = (double)(clock() - c0) * 1000.0 / CLOCKS_PER_SEC / n; printf("bench %s: %.3f ms/frame\n", t + 1, ms); continue; }
        if (t[0] == 'd') { int x0, y0, x1, y1, ms = 250; if (sscanf(t + 1, "%d,%d,%d,%d,%d", &x0, &y0, &x1, &y1, &ms) < 4) continue; int n = ms / 16 + 1;
            menu_touch(x0, y0, 1); for (int i = 1; i <= n; i++) { now_ms += 16; menu_touch(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, 3); if (i % 2 == 0) { menu_tick(now_ms); frame(); } }
            menu_touch(x1, y1, 2); for (int i = 0; i < 3; i++) { now_ms += 33; menu_tick(now_ms); frame(); } continue; }
        if (t[0] == '!') { for (int i = 0; i < 12; i++) { now_ms += 33; menu_tick(now_ms); frame(); } save(dir, t + 1, 1); continue; }
        switch (t[0]) { case 'U': k = K_UP; break; case 'D': k = K_DOWN; break; case 'L': k = K_LEFT; break; case 'R': k = K_RIGHT; break; case 'S': k = K_MENU; break;
            case 'B': k = K_FN2; break; case 'H': k = K_HALF; break; case 'X': k = K_DIAL; break; case 'P': k = K_DISP; break; case 'w': frames = atoi(t + 1); break; case 'b': { int n = atoi(t + 1); for (int i = 0; i < n; i++) { now_ms += 33; menu_tick(now_ms); frame(); } frames = 0; } break; case 'O': menu_open(); break; case 'K': k = (u32)strtoul(t + 1, 0, 16); break; case 'T': menu_open(); menu_goto_tab(atoi(t + 1)); break; case 't': { int x, y; sscanf(t + 1, "%d,%d", &x, &y); menu_touch(x, y, 1); menu_touch(x, y, 2); } break; }
        if (k) menu_key(k, k);
        for (int i = 0; i < frames; i++) { now_ms += 33; menu_tick(now_ms); frame(); }
    }
    return 0;
}
