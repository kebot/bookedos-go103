// SPDX-License-Identifier: AGPL-3.0-only
/* panel.h: the pure rules for driving the Go 10.3's panel (docs/port-go103/03, E1, E3, E4, E8, E9). No I/O.
   Panel: 2480x1860 landscape. The user holds it portrait, 1860x2480 ("natural"). Host test: test/run.sh */
#ifndef GO103_PANEL_H
#define GO103_PANEL_H
#include <stdlib.h>
#include <string.h>

#define P_W 2480
#define P_H 1860
#define P_BLK 8
#define P_BW ((P_W + P_BLK - 1) / P_BLK)
#define P_BH ((P_H + P_BLK - 1) / P_BLK)   /* 1860 / 8 = 232.5: the last row of blocks is 4 px high */

struct prect { int l, t, w, h; };

/* ---- coordinates (E3): px = uy, py = P_H - 1 - ux */
static struct prect natural_to_panel(struct prect n) { struct prect p = { n.t, P_H - n.l - n.w, n.h, n.w }; return p; }
static struct prect panel_to_natural(struct prect p) { struct prect n = { P_H - p.t - p.h, p.l, p.h, p.w }; return n; }
/* a natural w x h picture as the panel stores it: h x w */
static void rotate_to_panel(const unsigned char *src, int w, int h, unsigned char *dst) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) dst[(w - 1 - x) * h + y] = src[y * w + x];
}

/* ---- the display mode decides (E1): any other panel gets nothing */
static int mode_is_go103(int w, int h, const char *model) { return w == P_W && h == P_H && model && !strcmp(model, "Go103"); }

/* ---- what may be sent (E9) */
struct psend { struct prect r; int wave, full; };
enum { PS_OK = 0, PS_KILLED, PS_WAVE, PS_MODE, PS_RECT, PS_EARLY };
static const char *const ps_name[] = { "ok", "stop file present", "wave not allowed (1, 2, 4)", "mode not 0 or 1", "empty or outside the panel", "too soon after the last update" };
static int wave_allowed(int w) { return w == 1 || w == 2 || w == 4; }
/* time before anything else may be sent: ceilings from the Color 7 (a full pass took up to 1.04 s) until E14 measures them here */
static double wave_ceiling(int wave, int full) { return full ? 1.6 : wave == 2 ? 1.3 : 0.7; }
static int send_check(struct psend *s, int killed, double t, double free_at) {
    if (killed) return PS_KILLED;
    if (!wave_allowed(s->wave)) return PS_WAVE;
    if (s->full != 0 && s->full != 1) return PS_MODE;
    long l = s->r.l, T = s->r.t, r = l + s->r.w, b = T + s->r.h;
    if (s->r.w <= 0 || s->r.h <= 0) return PS_RECT;
    if (l < 0) l = 0;
    if (T < 0) T = 0;
    if (r > P_W) r = P_W;
    if (b > P_H) b = P_H;
    if (r <= l || b <= T) return PS_RECT;
    s->r.l = (int)l; s->r.t = (int)T; s->r.w = (int)(r - l); s->r.h = (int)(b - T);
    if (t < free_at) return PS_EARLY;
    return PS_OK;
}

/* ---- change detection (E4): block means; the last row covers only its real pixels */
static void blocks_build(const unsigned char *px, size_t pitch, unsigned char *out) {
    unsigned sum[P_BW];
    for (int by = 0; by < P_BH; by++) {
        int y1 = (by + 1) * P_BLK; if (y1 > P_H) y1 = P_H;
        memset(sum, 0, sizeof sum);
        for (int y = by * P_BLK; y < y1; y++) {
            const unsigned char *row = px + (size_t)y * pitch;
            for (int bx = 0; bx < P_BW; bx++) {
                const unsigned char *q = row + (size_t)bx * P_BLK * 4; unsigned a = 0;
                for (int k = 0; k < P_BLK * 4; k += 4) a += q[k] + q[k + 1] + q[k + 2];
                sum[bx] += a;
            }
        }
        for (int bx = 0; bx < P_BW; bx++) out[by * P_BW + bx] = (unsigned char)(sum[bx] / (unsigned)(P_BLK * (y1 - by * P_BLK) * 3));
    }
}
static int blocks_diff(const unsigned char *a, const unsigned char *b, int limit, struct prect *out) {
    int x0 = P_BW, y0 = P_BH, x1 = -1, y1 = -1;
    for (int y = 0; y < P_BH; y++) for (int x = 0; x < P_BW; x++) if (abs((int)a[y * P_BW + x] - (int)b[y * P_BW + x]) > limit) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    if (x1 < 0) return 0;
    out->l = x0 * P_BLK; out->t = y0 * P_BLK; out->w = (x1 - x0 + 1) * P_BLK; out->h = (y1 - y0 + 1) * P_BLK;
    if (out->t + out->h > P_H) out->h = P_H - out->t;
    return 1;
}
static struct prect prect_union(struct prect a, struct prect b) {
    if (a.w <= 0) return b;
    if (b.w <= 0) return a;
    int l = a.l < b.l ? a.l : b.l, t = a.t < b.t ? a.t : b.t, r = a.l + a.w > b.l + b.w ? a.l + a.w : b.l + b.w, m = a.t + a.h > b.t + b.h ? a.t + a.h : b.t + b.h;
    struct prect c = { l, t, r - l, m - t }; return c;
}

/* ---- when the plain follower sends: the picture was still for 0.12 s, or has waited 1 s; never before the panel is free */
static int follow_due(double t, double first_change, double last_change, double free_at) {
    return first_change > 0 && t >= free_at && (t - last_change >= 0.12 || t - first_change >= 1.0);
}

/* ---- the command line (E8): only send, marks and run with --go may ever open /dev/ebc */
enum pcmd { PC_BAD = 0, PC_OBSERVE, PC_SEND, PC_MARKS, PC_RUN };
struct pargs { enum pcmd cmd; int go, seconds; struct psend s; };
static int pint(const char *s, int *out) { char *e; long v = strtol(s, &e, 10); if (!*s || *e || v < -100000 || v > 100000) return 0; *out = (int)v; return 1; }
static struct pargs pargs_parse(int argc, const char *const *argv) {
    struct pargs a; memset(&a, 0, sizeof a);
    const struct pargs bad = a;
    if (argc < 2) return bad;
    int n = argc;
    if (!strcmp(argv[n - 1], "--go")) { a.go = 1; n--; }
    if (n < 2) return bad;
    const char *c = argv[1];
    if ((!strcmp(c, "observe") || !strcmp(c, "run")) && n == 3 && pint(argv[2], &a.seconds) && a.seconds > 0) { a.cmd = c[0] == 'o' ? PC_OBSERVE : PC_RUN; if (a.cmd == PC_OBSERVE && a.go) return bad; return a; }
    if (!strcmp(c, "marks") && n == 2) { a.cmd = PC_MARKS; return a; }
    if (!strcmp(c, "send") && n == 8 && pint(argv[2], &a.s.r.l) && pint(argv[3], &a.s.r.t) && pint(argv[4], &a.s.r.w) && pint(argv[5], &a.s.r.h) && pint(argv[6], &a.s.wave) && pint(argv[7], &a.s.full)) { a.cmd = PC_SEND; return a; }
    return bad;
}
static int may_open_ebc(const struct pargs *a) { return a->go && (a->cmd == PC_SEND || a->cmd == PC_MARKS || a->cmd == PC_RUN); }

/* ---- the rotation test mark (E11): a 96 px "F" in natural coordinates; upright only when the turn is right */
#define MARK 96
static int mark_black(int x, int y) {
    if (x < 4 || y < 4 || x >= MARK - 4 || y >= MARK - 4) return 1;
    if (x >= 24 && x < 36 && y >= 16 && y < 80) return 1;
    if (y >= 16 && y < 28 && x >= 24 && x < 72) return 1;
    return y >= 42 && y < 54 && x >= 24 && x < 60;
}
static struct prect mark_rect(int corner) {   /* 0 top left, 1 top right, 2 bottom left, 3 bottom right, as the user sees it */
    struct prect n = { corner & 1 ? P_H - MARK : 0, corner & 2 ? P_W - MARK : 0, MARK, MARK }; return n;
}
#endif
