// SPDX-License-Identifier: AGPL-3.0-only
/* Host tests of panel_geom.h: test/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include "coord.h"
#include "panel_geom.h"
static int n, bad;
#define T(c) do { n++; if (!(c)) { bad++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
/* the daemon's block code before the Go 10.3: whole blocks turned */
static void old_blocks(const unsigned char *pic, int rot, int W, int H, int w, int rows, unsigned char *out) {
    int BW = W / 8, BH = H / 8; static unsigned sum[400];
    memset(out, 0, (size_t)BW * BH);
    for (int y = 0; y < rows; y++) { const unsigned char *row = pic + (size_t)y * w * 4;
        if (y % 8 == 0) memset(sum, 0, sizeof sum);
        for (int x = 0; x < w; x++) sum[x / 8] += row[x * 4] + row[x * 4 + 1] + row[x * 4 + 2];
        if (y % 8 == 7) for (int lx = 0; lx < w / 8; lx++) { int ly = y / 8, px, py;
            switch (rot) { case 1: px = BW - 1 - ly; py = lx; break; case 2: px = BW - 1 - lx; py = BH - 1 - ly; break; case 3: px = ly; py = BH - 1 - lx; break; default: px = lx; py = ly; }
            if (px < BW && py < BH) out[py * BW + px] = (unsigned char)(sum[lx] / 192); } }
}
static void new_blocks(const unsigned char *pic, int rot, int W, int H, int w, int rows, unsigned char *out) {
    unsigned *s = calloc((size_t)geom_blocks(W) * geom_blocks(H), sizeof *s);
    for (int y = 0; y < rows; y++) blk_row(s, rot, W, H, y, pic + (size_t)y * w * 4, w);
    blk_done(s, rot, W, H, rows, out); free(s);
}
/* plainly correct: turn the whole picture, then average each block */
static void slow_blocks(const unsigned char *pic, int rot, int W, int H, int w, int h, unsigned char *out) {
    unsigned char *p = malloc((size_t)W * H * 4); int bw = (W + 7) / 8;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { unsigned px, py; geom_to_panel(rot, x, y, W, H, &px, &py); memcpy(p + ((size_t)py * W + px) * 4, pic + ((size_t)y * w + x) * 4, 4); }
    for (int by = 0; by < (H + 7) / 8; by++) for (int bx = 0; bx < bw; bx++) { unsigned a = 0, c = 0;
        for (int y = by * 8; y < by * 8 + 8 && y < H; y++) for (int x = bx * 8; x < bx * 8 + 8 && x < W; x++, c += 3) { const unsigned char *q = p + ((size_t)y * W + x) * 4; a += q[0] + q[1] + q[2]; }
        out[by * bw + bx] = (unsigned char)(a / c); }
    free(p);
}
static unsigned char a[320 * 320], b[320 * 320];
int main(void) {
    const char *m103 = "Qualcomm Technologies, Inc. Khaje IDP BOOXGo103", *other = "Qualcomm Technologies, Inc. Bengal IDP";
    T(device_pick("go103", m103, 1, 1) == DEV_GO103);
    T(device_pick("go103", other, 1, 1) == DEV_NONE); T(device_pick("go103", "", 1, 1) == DEV_NONE); T(device_pick("go103", m103, 0, 1) == DEV_NONE);
    T(device_pick("", m103, 1, 1) == DEV_NONE); T(device_pick("go7", m103, 1, 1) == DEV_NONE); T(device_pick("palma1", m103, 1, 1) == DEV_NONE);
    T(device_pick("Go103", m103, 1, 1) == DEV_NONE); T(device_pick("go1033", m103, 1, 1) == DEV_NONE);
    /* as before the Go 10.3 */
    T(device_pick("", other, 1, 1) == DEV_GO7); T(device_pick("go7", other, 1, 0) == DEV_GO7); T(device_pick("go7", "", 0, 0) == DEV_GO7);
    T(device_pick("", other, 0, 1) == DEV_NONE); T(device_pick("palma1", other, 0, 1) == DEV_PALMA1); T(device_pick("palma1", other, 1, 1) == DEV_NONE);
    T(device_pick("palma1", other, 0, 0) == DEV_NONE); T(device_pick("kobo", other, 1, 1) == DEV_NONE);

    for (unsigned w = 0; w < 300; w++) { unsigned l = 0, t = 0, ww = 8, h = 8, wave = w, mode = w; T(send_clip(&l, &t, &ww, &h, &wave, &mode, 2480, 1860)); T(wave == (w == 1 || w == 4 ? w : 2)); T(mode <= 1); }
    { unsigned l = 2400, t = 1800, w = 500, h = 500, v = 2, m = 0; T(send_clip(&l, &t, &w, &h, &v, &m, 2480, 1860) && w == 80 && h == 60); }
    { unsigned l = 8, t = 8, w = ~0u, h = ~0u, v = 2, m = 0; T(send_clip(&l, &t, &w, &h, &v, &m, 2480, 1860) && w == 2472 && h == 1852); }
    { unsigned l = 2480, t = 0, w = 8, h = 8, v = 2, m = 0; T(!send_clip(&l, &t, &w, &h, &v, &m, 2480, 1860)); }
    { unsigned l = 0, t = 0, w = 0, h = 8, v = 2, m = 0; T(!send_clip(&l, &t, &w, &h, &v, &m, 2480, 1860)); }
    { unsigned x, y; geom_to_panel(3, 0, 0, 2480, 1860, &x, &y); T(x == 0 && y == 1859); geom_to_panel(3, 1859, 2479, 2480, 1860, &x, &y); T(x == 2479 && y == 0); }

    T(go103_frames(2, 24) == 29 && go103_frames(1, 24) == 16 && go103_frames(4, 24) == 8);   /* the driver's own list at 24 C */
    T(go103_frames(2, 23) == 34 && go103_frames(2, 0) == 103 && go103_frames(2, -100) == 103 && go103_frames(1, 60) == 10 && go103_frames(12, 24) == 29);
    for (int c = -20; c < 60; c++) for (int w = 1; w <= 4; w++) { T(go103_frames(w, c) >= go103_frames(w, c + 1)); T(go103_gate_s(w, c) > go103_frames(w, c + GO103_TEMP_MARGIN) / 85.0 + 0.12); }
    T(shell_is_query("/system/bin/getprop sys.boot_completed | /system/bin/grep -q 1")); T(shell_is_query("/system/bin/settings get secure x"));
    T(!shell_is_query("/system/bin/svc power reboot")); T(!shell_is_query("/system/bin/settings put secure x 1")); T(!shell_is_query("/system/bin/getprop a; reboot"));
    T(!shell_is_query("/system/bin/getprop a | /system/bin/sh")); T(!shell_is_query("/system/bin/getprop a | /system/bin/grep b | sh")); T(!shell_is_query("/system/bin/getprop a > /data/x")); T(!shell_is_query("/system/bin/getprop $(reboot)")); T(!shell_is_query(""));
    T(pen_caps(1, 1, 0, 1, 1)); T(!pen_caps(1, 1, 1, 1, 1)); T(!pen_caps(0, 1, 1, 0, 0)); T(!pen_caps(1, 0, 0, 1, 1));
    { int s = side_buttons(0, 0, 1); s = side_buttons(s, 1, 1); T(s == 3); s = side_buttons(s, 0, 0); T(s == 2); s = side_buttons(s, 1, 0); T(s == 0); }
    { unsigned x = 0, y = 0, w = 1860, h = 2480; T(natural_to_panel(&x, &y, &w, &h, 2480, 1860) && !x && !y && w == 2480 && h == 1860); }
    { unsigned x = 10, y = 20, w = 30, h = 40; T(natural_to_panel(&x, &y, &w, &h, 2480, 1860) && x == 20 && y == 1820 && w == 40 && h == 30); }
    { unsigned x = 1850, y = 2470, w = 65535, h = 65535; T(natural_to_panel(&x, &y, &w, &h, 2480, 1860) && x == 2470 && y == 0 && w == 10 && h == 10); }
    { unsigned x = 1860, y = 0, w = 1, h = 1; T(!natural_to_panel(&x, &y, &w, &h, 2480, 1860)); x = 0; y = 2480; w = 1; T(!natural_to_panel(&x, &y, &w, &h, 2480, 1860)); }
    {   /* a picture turned the same way as single pixels, in a box of an odd size, nothing outside it touched */
        unsigned nx = 101, ny = 207, nw = 37, nh = 51, x = nx, y = ny, w = nw, h = nh; natural_to_panel(&x, &y, &w, &h, 2480, 1860);
        unsigned *src = malloc(nw * nh * 4), *pan = calloc(2496 * 1860, 4); int ok = 1; for (unsigned i = 0; i < nw * nh; i++) src[i] = i + 1;
        pic_turn((unsigned char *)src, w, h, (unsigned char *)(pan + (size_t)y * 2496 + x), 2496 * 4);
        for (unsigned j = 0; j < nh; j++) for (unsigned i = 0; i < nw; i++) { unsigned px, py; geom_to_panel(3, nx + i, ny + j, 2480, 1860, &px, &py); if (pan[(size_t)py * 2496 + px] != src[j * nw + i]) ok = 0; pan[(size_t)py * 2496 + px] = 0; }
        for (size_t i = 0; i < 2496u * 1860; i++) if (pan[i]) ok = 0;
        T(ok); free(src); free(pan); }
    T(user_row(3, 48, 900, 2480, 1860, 8) == 48 && user_row(0, 48, 900, 2480, 1860, 8) == 900 && user_row(1, 2472, 0, 2480, 1860, 8) == 0 && user_row(2, 0, 1852, 2480, 1860, 8) == 0);

    {   /* the typing caret on its side */
        struct crect up = crect_make(100, 400, 4, 50), side = crect_make(400, 100, 50, 4); struct caret c; memset(&c, 0, sizeof c);
        T(caret_shape(up) && !caret_shape(side)); caret_turned = 1; T(!caret_shape(up) && caret_shape(side));
        T(!caret_seen(&c, side, 1.0) && caret_seen(&c, side, 1.5)); struct crect l = caret_line(&c, 2.0, 2480, 1860);
        T(l.l == 384 && l.r == 466 && l.t == 0 && l.b == 1860); T(crect_empty(caret_line(&c, 20.0, 2480, 1860))); caret_turned = 0; }

    static const int sz[][2] = { {1264, 1680}, {1648, 824}, {2480, 1860} };
    for (int d = 0; d < 3; d++) for (int rot = 0; rot < 4; rot++) {
        int W = sz[d][0], H = sz[d][1], w = rot & 1 ? H : W, h = rot & 1 ? W : H; size_t len = (size_t)w * h * 4, g = (size_t)geom_blocks(W) * geom_blocks(H);
        unsigned char *pic = malloc(len); unsigned s = 7u + d * 4 + rot; for (size_t i = 0; i < len; i++) { s = s * 1103515245u + 12345u; pic[i] = s >> 16; }
        new_blocks(pic, rot, W, H, w, h, a); slow_blocks(pic, rot, W, H, w, h, b); T(!memcmp(a, b, g));
        if (d < 2) for (int cut = 0; cut < 4; cut++) { int rows = cut == 0 ? h : cut == 1 ? 0 : cut == 2 ? 100 : h - 3; new_blocks(pic, rot, W, H, w, rows, a); old_blocks(pic, rot, W, H, w, rows, b); T(!memcmp(a, b, g)); }
        /* one 16x16 mark in each corner changes only blocks there, and is never missed */
        memset(pic, 255, len); new_blocks(pic, rot, W, H, w, h, b);
        for (int c = 0; c < 4; c++) { int x0 = c & 1 ? w - 16 : 0, y0 = c & 2 ? h - 16 : 0; unsigned px, py; geom_to_panel(rot, x0 + 8, y0 + 8, W, H, &px, &py);
            for (int y = 0; y < 16; y++) memset(pic + ((size_t)(y0 + y) * w + x0) * 4, 0, 64);
            new_blocks(pic, rot, W, H, w, h, a); int hit = 0, stray = 0;
            for (size_t i = 0; i < g; i++) if (a[i] != b[i]) { int bx = i % geom_blocks(W), by = i / geom_blocks(W); hit++; if (abs(bx - (int)px / 8) > 2 || abs(by - (int)py / 8) > 2) stray++; }
            T(hit >= 4 && !stray);
            for (int y = 0; y < 16; y++) memset(pic + ((size_t)(y0 + y) * w + x0) * 4, 255, 64); }
        free(pic);
    }
    { unsigned char q[20] = { 0x1e,0x1d,0x17,255, 0xf0,0xee,0xe7,255, 0x80,0x80,0x80,7, 0x90,0x90,0x90,9, 1,2,3,4 }; geom_bw(q, 4);   /* dark text black, tinted page white, alpha and the next pixel kept */
      T(!q[0] && !q[1] && !q[2] && q[3] == 255); T(q[4] == 255 && q[6] == 255); T(!q[8] && q[11] == 7); T(q[12] == 255 && q[15] == 9); T(q[16] == 1 && q[19] == 4); }
    for (unsigned w = 1; w < 70; w++) {   /* the vector paths against the plain ones */
        unsigned char q[70 * 4], z[70 * 4]; unsigned a1[10] = {0}, a2[10] = {0}; for (unsigned i = 0; i < sizeof q; i++) q[i] = z[i] = (unsigned char)rand();
        blk_row(a1, 0, w, 8, 0, q, w); for (unsigned x = 0; x < w; x++) a2[x / 8] += q[x * 4] + q[x * 4 + 1] + q[x * 4 + 2];
        T(!memcmp(a1, a2, sizeof a1)); geom_bw(q, w); int ok = 1;
        for (unsigned x = 0; x < 70; x++) { unsigned char *o = z + x * 4, g = x < w ? ((o[0] + 2 * o[1] + o[2]) / 4 < 0x90 ? 0 : 255) : 0; for (int c = 0; c < 4; c++) if (q[x * 4 + c] != (x < w && c < 3 ? g : o[c])) ok = 0; }
        T(ok);
    }
    {   /* every word the apps send (run.sh lists them from the sources) has its place; the sleep, wake and lock words do nothing */
        static const struct { const char *ev; int k; } e[] = { {"HEARTBEAT",1}, {"SERVICE_UP keyguard=0",1}, {"WINDOW a.b c.D keyguard=1",1}, {"ROTATION 1",1}, {"ROTATED",1}, {"NIGHT 1",1},
            {"STOCK_TEMP a fast",1}, {"SCROLL_GESTURE",1}, {"SCROLL down 5px sent",1}, {"DRAG 1",1}, {"STATUS_ICONS",1}, {"OPEN_SHADE",2}, {"SLEEP_REQUEST",2}, {"REBOOT",2}, {"POWER_OFF",2},
            {"OPEN_PANEL",3}, {"SET wifi 1",3}, {"LAUNCH a/b c",3}, {"CLOSE_ALL",3}, {"TZ_SET Europe/Paris",3}, {"AUTO_ROTATE 1",0},
            {"SCREEN_OFF",0}, {"SCREEN_ON keyguard=1",0}, {"UNLOCKED",0}, {"SHUTDOWN",0}, {"LOCK_SHOWN",0}, {"LOCK_IDLE",0}, {"SLEEP_SCREEN_SHOWN",0}, {"POWERED_OFF_SHOWN",0}, {"POWER plugged=1",0},
            {"COVER_RAW prox=1",0}, {"COVER_SENSE covered=1",0}, {"ANIM_BOX off",0}, {"TOUCH_LOCK 1",0}, {"QS_CLICK a/b",0}, {"QS_ADD a/b",0}, {"SETX 1",0}, {"",0} };
        for (size_t i = 0; i < sizeof e / sizeof *e; i++) T(go103_event_kind(e[i].ev) == e[i].k);
#ifdef EVENT_WORDS
        static const char *const w[] = { EVENT_WORDS }; for (size_t i = 0; i < sizeof w / sizeof *w; i++) { int known = 0; for (size_t j = 0; j < sizeof e / sizeof *e; j++) { size_t l = strcspn(e[j].ev, " "); known |= l && strlen(w[i]) == l && !strncmp(w[i], e[j].ev, l); } if (!known) printf("event word without a place: %s\n", w[i]); T(known); }
#endif
    }
    { char o[64]; T(a11y_others("a.b/.C$D:e/f.G", 1, o, sizeof o) && !strcmp(o, ":a.b/.C\\$D:e/f.G")); T(!a11y_others("a.b/.C", 0, o, sizeof o)); T(!a11y_others("a;b", 1, o, sizeof o)); T(!a11y_others("a'b", 1, o, sizeof o)); T(!a11y_others("a.b/.Cccccccccccccccccccccccccccccccccc", 1, o, sizeof o)); }
    printf("panel_geom: %d cases, %d failed\n", n, bad); return bad != 0;
}
