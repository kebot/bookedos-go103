#include <stdio.h>
#include "../panel.h"
static int bad, n;
#define OK(c, w) do { n++; if (!(c)) { bad++; printf("FAIL %s\n", w); } } while (0)
static struct pargs P(const char *l) { static char b[256]; const char *v[16]; int c = 0; snprintf(b, sizeof b, "%s", l); for (char *t = strtok(b, " "); t; t = strtok(0, " ")) v[c++] = t; return pargs_parse(c, v); }
int main(void) {
    struct prect a = natural_to_panel((struct prect){ 0, 0, 1, 1 }), z = natural_to_panel((struct prect){ 1859, 2479, 1, 1 });
    OK(a.l == 0 && a.t == 1859 && z.l == 2479 && z.t == 0, "corners");
    int same = 1; for (int i = 0; i < 2000; i++) { struct prect r = { rand() % 1800, rand() % 2400, 1 + rand() % 60, 1 + rand() % 80 }, q = panel_to_natural(natural_to_panel(r)), p = natural_to_panel(r); same &= !memcmp(&r, &q, sizeof r) && p.l >= 0 && p.t >= 0 && p.l + p.w <= P_W && p.t + p.h <= P_H; } OK(same, "round trip stays inside");
    unsigned char s[6] = { 1, 2, 3, 4, 5, 6 }, d[6], want[6] = { 3, 6, 2, 5, 1, 4 }; rotate_to_panel(s, 3, 2, d); OK(!memcmp(d, want, 6), "3x2 picture");
    OK(mode_is_go103(2480, 1860, "Go103") && !mode_is_go103(1264, 1680, "Go103") && !mode_is_go103(2480, 1860, "Go7") && !mode_is_go103(2480, 1860, "") && !mode_is_go103(2480, 1860, 0), "other panels get nothing");
    struct psend g = { { -5, -5, 10, 10 }, 2, 0 }; OK(send_check(&g, 0, 9, 0) == PS_OK && g.r.l == 0 && g.r.w == 5 && g.r.h == 5, "clip low");
    g = (struct psend){ { 2476, 1856, 50, 50 }, 1, 1 }; OK(send_check(&g, 0, 9, 0) == PS_OK && g.r.w == 4 && g.r.h == 4, "clip high");
    g = (struct psend){ { 2480, 0, 8, 8 }, 2, 0 }; OK(send_check(&g, 0, 9, 0) == PS_RECT, "outside");
    g = (struct psend){ { 2147483000, 0, 2147483000, 8 }, 2, 0 }; OK(send_check(&g, 0, 9, 0) == PS_RECT, "no overflow");
    for (int w = -1; w < 300; w++) { g = (struct psend){ { 0, 0, 8, 8 }, w, 0 }; OK((send_check(&g, 0, 9, 0) == PS_OK) == (w == 1 || w == 2 || w == 4), "waves"); }
    g = (struct psend){ { 0, 0, 8, 8 }, 2, 2 }; OK(send_check(&g, 0, 9, 0) == PS_MODE, "mode");
    g = (struct psend){ { 0, 0, 8, 8 }, 2, 0 }; OK(send_check(&g, 1, 9, 0) == PS_KILLED && send_check(&g, 0, 9, 9.1) == PS_EARLY, "stop file, pacing");
    size_t pitch = 2496 * 4; unsigned char *px = malloc(pitch * P_H); memset(px, 255, pitch * P_H);   /* exact size: the sanitizer sees any read past the end */
    static unsigned char r[P_BW * P_BH], c[P_BW * P_BH]; blocks_build(px, pitch, r); OK(r[0] == 255 && r[P_BW * P_BH - 1] == 255, "short last row is a true mean");
    struct { int x, y; } co[4] = { { 0, 0 }, { 2464, 0 }, { 0, 1844 }, { 2464, 1844 } };
    for (int i = 0; i < 4; i++) { for (int y = 0; y < 16; y++) memset(px + (co[i].y + y) * pitch + co[i].x * 4, 0, 64); struct prect q; blocks_build(px, pitch, c);
        OK(blocks_diff(c, r, 1, &q) && q.l <= co[i].x && q.t <= co[i].y && q.l + q.w >= co[i].x + 16 && q.t + q.h >= co[i].y + 16 && q.l + q.w <= P_W && q.t + q.h <= P_H && q.w <= 24 && q.h <= 24, "corner patch"); memset(px, 255, pitch * P_H); }
    memset(px + 1859 * pitch + 2479 * 4, 0, 4); struct prect q; blocks_build(px, pitch, c); OK(blocks_diff(c, r, 1, &q) && q.t + q.h == P_H && q.l + q.w == P_W, "last pixel");
    OK(!blocks_diff(r, r, 1, &q), "no change"); memset(px, 255, pitch * P_H); memset(px + 9 * pitch + 2480 * 4, 0, 64); blocks_build(px, pitch, c); OK(!blocks_diff(c, r, 1, &q), "padding is ignored"); free(px);
    OK(!follow_due(5, 0, 0, 0) && !follow_due(5, 4.95, 4.95, 0) && follow_due(5, 4.8, 4.85, 0) && follow_due(5, 3.9, 4.99, 0) && !follow_due(5, 1, 1, 5.1), "follower");
    struct pargs p = P("x observe 5"); OK(p.cmd == PC_OBSERVE && !may_open_ebc(&p), "observe"); p = P("x observe 5 --go"); OK(p.cmd == PC_BAD, "observe never goes");
    p = P("x send 0 0 8 8 2 0"); OK(p.cmd == PC_SEND && !may_open_ebc(&p), "dry by default"); p = P("x send 0 0 8 8 2 0 --go"); OK(may_open_ebc(&p) && p.s.wave == 2, "go");
    p = P("x run 9 --go"); OK(p.cmd == PC_RUN && may_open_ebc(&p), "run"); const char *no[] = { "x", "x --go", "x run", "x run 0", "x run -4 --go", "x send 0 0 8 8 2", "x send 0 0 8 8 2 0 9", "x send a 0 8 8 2 0", "x marks 1", "x erase --go" };
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) { p = P(no[i]); OK(p.cmd == PC_BAD && !may_open_ebc(&p), no[i]); }
    int in = 1; for (int i = 0; i < 4; i++) { struct prect m = natural_to_panel(mark_rect(i)); in &= m.l >= 0 && m.t >= 0 && m.l + m.w <= P_W && m.t + m.h <= P_H; } OK(in, "marks inside");
    printf("%d checks, %d failed\n", n, bad); return bad != 0;
}
