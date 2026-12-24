/* SPDX-License-Identifier: AGPL-3.0-only
   Which device this is, what may be sent to its panel, and how the screen divides into blocks. Pure: no I/O, host-tested
   by test/panel_geom_test.c. */
#ifndef PANEL_GEOM_H
#define PANEL_GEOM_H
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <string.h>

enum { DEV_NONE = -1, DEV_GO7 = 0, DEV_PALMA1 = 1, DEV_GO103 = 2 };
/* word: the image's device file ("" = no file, a Go 7 image from before it existed). dt_model: /proc/device-tree/model,
   from the tablet's own boot image, so a wrong system image cannot change it. DEV_NONE: send nothing at all. */
static int device_pick(const char *word, const char *dt_model, int has_sepdc, int has_ebc_class) {
    int is_103 = dt_model && strstr(dt_model, "BOOXGo103") != NULL;
    if (!strcmp(word, "go103")) return is_103 && has_sepdc && has_ebc_class ? DEV_GO103 : DEV_NONE;
    if (is_103) return DEV_NONE;
    if (!strcmp(word, "palma1")) return has_ebc_class && !has_sepdc ? DEV_PALMA1 : DEV_NONE;
    if (word[0] && strcmp(word, "go7")) return DEV_NONE;
    return !has_sepdc && has_ebc_class ? DEV_NONE : DEV_GO7;
}

/* Palma and Go 10.3: only what was seen working on the glass. Waves 1 (DU), 2 (GC16), 4 (A2), anything else becomes GC16;
   mode 0 or 1; the rectangle clipped to the panel. 0 = nothing left to send. */
static int send_clip(unsigned *l, unsigned *t, unsigned *w, unsigned *h, unsigned *wave, unsigned *mode, unsigned W, unsigned H) {
    if (*wave != 1 && *wave != 2 && *wave != 4) *wave = 2;
    if (*mode > 1) *mode = 1;
    if (*l >= W || *t >= H || !*w || !*h) return 0;
    if (*w > W - *l) *w = W - *l;
    if (*h > H - *t) *h = H - *t;
    return 1;
}

/* Go 10.3 timing. Frames per update from its own waveform file (400_B207_HC4C01_ED103KC2C6), decoded for all 14
   temperature ranges; the row for 24 C matches the driver's own list, and 29 frames per GC16 was counted on the glass. */
#define GO103_FRAME_S (1 / 85.0)
#define GO103_TEMP_MARGIN 3
static int go103_frames(int wave, int c) {
    static const int from[14] = { 0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 38, 43 };
    static const int du[14] = { 53, 45, 39, 34, 29, 25, 21, 18, 16, 14, 13, 12, 11, 10 }, a2[14] = { 28, 25, 23, 20, 17, 14, 12, 10, 8, 8, 8, 8, 8, 8 },
                     gc[14] = { 103, 87, 75, 65, 56, 47, 39, 34, 29, 29, 29, 29, 29, 29 };
    int i = 13; while (i > 0 && c < from[i]) i--;
    return wave == 1 ? du[i] : wave == 4 ? a2[i] : gc[i];
}
/* Timed on the glass (2026-12-24): the first frame 90-120 ms after the send, then the frames; an update that comes early is
   queued by the driver, never lost, so no more than a small margin. An unreadable temperature counts as the coldest row. */
static double go103_gate_s(int wave, int c) { return 0.10 + go103_frames(wave, c + GO103_TEMP_MARGIN) * GO103_FRAME_S + 0.03; }

/* a row of 32-bit pixels in pure black and white; the alpha byte stays */
static void geom_bw(unsigned char *p, unsigned w) {
    unsigned x = 0;
#if defined(__aarch64__)
    for (; x + 16 <= w; x += 16, p += 64) {
        uint8x16x4_t v = vld4q_u8(p);
        uint16x8_t lo = vaddq_u16(vaddl_u8(vget_low_u8(v.val[0]), vget_low_u8(v.val[2])), vshll_n_u8(vget_low_u8(v.val[1]), 1)), hi = vaddq_u16(vaddl_u8(vget_high_u8(v.val[0]), vget_high_u8(v.val[2])), vshll_n_u8(vget_high_u8(v.val[1]), 1));
        uint8x16_t g = vcgeq_u8(vcombine_u8(vshrn_n_u16(lo, 2), vshrn_n_u16(hi, 2)), vdupq_n_u8(0x90)); v.val[0] = v.val[1] = v.val[2] = g; vst4q_u8(p, v);
    }
#endif
    for (; x < w; x++, p += 4) p[0] = p[1] = p[2] = (p[0] + 2 * p[1] + p[2]) / 4 < 0x90 ? 0 : 255;
}

/* the shell commands --panel-only lets through: they only read */
static int shell_is_query(const char *cmd) {
    if (strpbrk(cmd, ";&<>`$(")) return 0;
    const char *p = strchr(cmd, '|'); if (p && strncmp(p, "| /system/bin/grep ", 19)) return 0;
    if (p && strchr(p + 1, '|')) return 0;
    return !strncmp(cmd, "/system/bin/getprop ", 20) || !strncmp(cmd, "/system/bin/settings get ", 25);
}
/* the owner's other accessibility services as ":a:b" for a command inside sh -c '...': a nested class has a $ in its name. 0: not
   the whole list, or a character that does not belong there; nothing may be written then. */
static int a11y_others(const char *acc, int whole, char *out, size_t n) {
    size_t o = 0; out[0] = 0;
    if (!whole || !acc[0] || acc[strspn(acc, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._/:$-")] || n < 2 * strlen(acc) + 2) return 0;
    for (out[o++] = ':'; *acc; acc++) { if (*acc == '$') out[o++] = '\\'; out[o++] = *acc; }
    out[o] = 0; return 1;
}
/* Go 10.3 under --panel-only (docs/port-go103/08): what an E-Ink Settings event may do. Android keeps the power key, the cover,
   the lock screen, the screen timeout and the charger there, so the Go 7's own sleep, wake and lock paths must never start:
   their last steps are held commands and the panel would stay frozen. 0 nothing, 1 as elsewhere with commands still held,
   2 go103_action's, 3 as elsewhere with its commands. A word in no list is 0. */
static int go103_event_kind(const char *ev) {
    static const char *const k1[] = { "HEARTBEAT", "SERVICE_UP", "WINDOW", "ROTATION", "ROTATED", "NIGHT", "STOCK_TEMP", "SCROLL_GESTURE", "SCROLL", "DRAG", "STATUS_ICONS" };
    static const char *const k2[] = { "OPEN_SHADE", "SLEEP_REQUEST", "REBOOT", "POWER_OFF" };
    static const char *const k3[] = { "OPEN_PANEL", "SET", "LAUNCH", "CLOSE_ALL", "TZ_SET" };
    size_t n = strcspn(ev, " ");
#define GO103_IN(l) for (size_t i = 0; i < sizeof l / sizeof *l; i++) if (strlen(l[i]) == n && !strncmp(l[i], ev, n))
    GO103_IN(k1) return 1;
    GO103_IN(k2) return 2;
    GO103_IN(k3) return 3;
#undef GO103_IN
    return 0;
}
static int pen_caps(int xy, int pressure, int multitouch, int btn_touch, int tool) { return xy && pressure && btn_touch && tool && !multitouch; }
/* both barrel buttons in one value, so letting one go does not cancel the other */
static int side_buttons(int cur, int second, int down) { int b = second ? 2 : 1; return down ? cur | b : cur & ~b; }

/* Go 10.3: a rectangle of the upright 1860 x 2480 screen as the panel holds it (rot 3), clipped. 0 = outside. */
static int natural_to_panel(unsigned *x, unsigned *y, unsigned *w, unsigned *h, unsigned W, unsigned H) {
    unsigned nx = *x, ny = *y, nw = *w, nh = *h;
    if (nx >= H || ny >= W || !nw || !nh) return 0;
    if (nw > H - nx) nw = H - nx;
    if (nh > W - ny) nh = W - ny;
    *x = ny; *y = H - nx - nw; *w = nh; *h = nw; return 1;
}
/* an app's 32-bit picture (h wide, w tall, upright) into a w x h box of the panel; small squares, for the cache */
static void pic_turn(const unsigned char *src, unsigned w, unsigned h, unsigned char *dst, size_t pitch) {
    for (unsigned ty = 0; ty < h; ty += 16) for (unsigned tx = 0; tx < w; tx += 16)
        for (unsigned y = ty; y < h && y < ty + 16; y++) for (unsigned x = tx; x < w && x < tx + 16; x++)
            memcpy(dst + (size_t)y * pitch + (size_t)x * 4, src + ((size_t)x * h + (h - 1 - y)) * 4, 4);
}
/* how far down the user's screen a panel block of side b starts */
static int user_row(int rot, int x, int y, int W, int H, int b) { return rot == 1 ? W - x - b : rot == 2 ? H - y - b : rot == 3 ? x : y; }

/* A pixel of the user's picture on the panel. rot: 0 as is, 1 panel x = W-1-y, 2 both mirrored, 3 panel y = H-1-x. */
static inline void geom_to_panel(int rot, unsigned x, unsigned y, unsigned W, unsigned H, unsigned *px, unsigned *py) {
    switch (rot) {
    case 1: *px = W - 1 - y; *py = x; break;
    case 2: *px = W - 1 - x; *py = H - 1 - y; break;
    case 3: *px = y; *py = H - 1 - x; break;
    default: *px = x; *py = y;
    }
}

/* Block means in PANEL order, from a picture in the user's orientation, row by row. Pixels are turned before they are
   grouped: 1860 / 8 is 232.5, so the last panel row of blocks is 4 px high and turning whole blocks would be 4 px off. */
#define GEOM_BLK 8
static inline unsigned geom_blocks(unsigned px) { return (px + GEOM_BLK - 1) / GEOM_BLK; }
static void blk_row(unsigned *sum, int rot, unsigned W, unsigned H, unsigned y, const unsigned char *row, unsigned w) {
    unsigned bw = geom_blocks(W);
    if (rot == 0) {   /* the common case, whole blocks at a time */
        unsigned *s = sum + (y / GEOM_BLK) * bw;
#if defined(__aarch64__)
        unsigned nx = 0;   /* a whole block at a time: 32 bytes, the three colours added up */
        for (; nx + GEOM_BLK <= w; nx += GEOM_BLK, row += 32, s++) { uint8x8x4_t v = vld4_u8(row); *s += vaddlv_u8(v.val[0]) + vaddlv_u8(v.val[1]) + vaddlv_u8(v.val[2]); }
        if (nx < w) { unsigned a = 0; for (; nx < w; nx++, row += 4) a += row[0] + row[1] + row[2]; *s += a; }
        return;
#endif
        for (unsigned x = 0; x < w; s++) { unsigned a = 0, e = x + GEOM_BLK < w ? x + GEOM_BLK : w; for (; x < e; x++, row += 4) a += row[0] + row[1] + row[2]; *s += a; }
        return;
    }
    for (unsigned x = 0; x < w; x++, row += 4) {
        unsigned px, py; geom_to_panel(rot, x, y, W, H, &px, &py);
        if (px < W && py < H) sum[(py / GEOM_BLK) * bw + px / GEOM_BLK] += row[0] + row[1] + row[2];
    }
}
/* rows: how many rows of the picture arrived. A block whose rows did not all arrive is 0, as before. */
static void blk_done(const unsigned *sum, int rot, unsigned W, unsigned H, unsigned rows, unsigned char *out) {
    unsigned bw = geom_blocks(W), bh = geom_blocks(H);
    for (unsigned by = 0; by < bh; by++) for (unsigned bx = 0; bx < bw; bx++) {
        unsigned x0 = bx * GEOM_BLK, y0 = by * GEOM_BLK, x1 = x0 + GEOM_BLK < W ? x0 + GEOM_BLK : W, y1 = y0 + GEOM_BLK < H ? y0 + GEOM_BLK : H;
        unsigned need = rot == 1 ? W - x0 : rot == 2 ? H - y0 : rot == 3 ? x1 : y1;
        out[by * bw + bx] = need > rows ? 0 : (unsigned char)(sum[by * bw + bx] / ((x1 - x0) * (y1 - y0) * 3));
    }
}
#endif
