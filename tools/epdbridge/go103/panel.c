// SPDX-License-Identifier: AGPL-3.0-only
/* go103-panel: the small, safe panel tool for the first trials (docs/port-go103/03, E8-E11). It changes no setting, starts no
   service, grabs no key and writes no sysfs file. Flags are always 0; schemes and Regal are not compiled in.
     go103-panel observe SECONDS                         watch frames; never opens /dev/ebc
     go103-panel send L T W H WAVE MODE [--go]           one update, panel pixels; wave 1 2 4, mode 0 partial 1 full
     go103-panel marks [--go]                            an F in each corner of the picture, sent one by one
     go103-panel run SECONDS [--go]                      follow the screen with plain GC16 updates
   Without --go it only prints what it would do. Stop: touch /data/local/tmp/panel.stop   Clean: touch /data/local/tmp/panel.full */
#define _GNU_SOURCE
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>
#include "panel.h"
#define STOP_FILE "/data/local/tmp/panel.stop"
#define FULL_FILE "/data/local/tmp/panel.full"
#define LOCK_FILE "/data/local/tmp/panel.lock"

struct ebc_update {   /* as epdbridge.c: Freescale's mxcfb_update_data */
    unsigned top, left, width, height, waveform_mode, update_mode, update_marker;
    int temp; unsigned flags; int dither, quant_bit;
    struct { unsigned phys_addr, width, height, alt_top, alt_left, alt_width, alt_height; } alt;
};
_Static_assert(sizeof(struct ebc_update) == 72, "update struct");
#define CMD_UPDATE 0x700c

static int drm = -1, ebc = -1; static double free_at; static unsigned marker; static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void nap(int ms) { poll(NULL, 0, ms); }

/* ---- the composed picture */
static uint32_t planes[64]; static unsigned nplanes;
static struct { unsigned char *map; size_t len; int fd; uint32_t id; unsigned w, h, pitch; int writable; } fb = { .fd = -1 };
static int drm_open(void) {
    drm = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (drm < 0) { perror("open card0"); return -1; }
    struct drm_set_client_cap cap = { DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1 }; ioctl(drm, DRM_IOCTL_SET_CLIENT_CAP, &cap);
    struct drm_mode_get_plane_res pr; memset(&pr, 0, sizeof pr); ioctl(drm, DRM_IOCTL_MODE_GETPLANERESOURCES, &pr);
    if (pr.count_planes > 64) pr.count_planes = 64;
    pr.plane_id_ptr = (uintptr_t)planes;
    if (ioctl(drm, DRM_IOCTL_MODE_GETPLANERESOURCES, &pr) < 0) { perror("planes"); return -1; }
    nplanes = pr.count_planes; return 0;
}
static int crtc_mode(int *w, int *h) {
    uint32_t c[8] = {0}; struct drm_mode_card_res r; memset(&r, 0, sizeof r);
    if (ioctl(drm, DRM_IOCTL_MODE_GETRESOURCES, &r) < 0) return -1;
    if (r.count_crtcs > 8) r.count_crtcs = 8;
    r.crtc_id_ptr = (uintptr_t)c; r.count_fbs = r.count_connectors = r.count_encoders = 0;
    if (ioctl(drm, DRM_IOCTL_MODE_GETRESOURCES, &r) < 0) return -1;
    for (unsigned i = 0; i < r.count_crtcs; i++) {
        struct drm_mode_crtc m; memset(&m, 0, sizeof m); m.crtc_id = c[i];
        if (!ioctl(drm, DRM_IOCTL_MODE_GETCRTC, &m) && m.mode_valid) { *w = m.mode.hdisplay; *h = m.mode.vdisplay; printf("crtc %u mode %ux%u@%u\n", c[i], m.mode.hdisplay, m.mode.vdisplay, m.mode.vrefresh); return 0; }
    }
    return -1;
}
static void fb_drop(void) { if (fb.map) munmap(fb.map, fb.len); if (fb.fd >= 0) close(fb.fd); fb.map = NULL; fb.fd = -1; fb.id = 0; }
static uint32_t live_id(void) {   /* the plane that carries a whole-panel buffer */
    for (unsigned i = 0; i < nplanes; i++) {
        struct drm_mode_get_plane p; memset(&p, 0, sizeof p); p.plane_id = planes[i];
        if (ioctl(drm, DRM_IOCTL_MODE_GETPLANE, &p) || !p.fb_id) continue;
        if (p.fb_id == fb.id) return p.fb_id;
        struct drm_mode_fb_cmd g; memset(&g, 0, sizeof g); g.fb_id = p.fb_id;
        if (ioctl(drm, DRM_IOCTL_MODE_GETFB, &g)) continue;
        struct drm_gem_close gc = { g.handle, 0 };
        int ok = g.height == P_H && g.width >= P_W && g.width <= P_W + 64 && g.bpp == 32 && g.pitch >= P_W * 4;
        if (!ok) { if (g.handle) ioctl(drm, DRM_IOCTL_GEM_CLOSE, &gc); continue; }
        if (!g.handle) { fprintf(stderr, "no buffer handle: needs root\n"); return 0; }
        struct drm_prime_handle ph; memset(&ph, 0, sizeof ph); ph.handle = g.handle; ph.flags = DRM_CLOEXEC | DRM_RDWR;
        int bad = ioctl(drm, DRM_IOCTL_PRIME_HANDLE_TO_FD, &ph); ioctl(drm, DRM_IOCTL_GEM_CLOSE, &gc);
        if (bad) { perror("export"); return 0; }
        fb_drop(); fb.len = (size_t)g.pitch * g.height; fb.writable = 1;
        fb.map = mmap(NULL, fb.len, PROT_READ | PROT_WRITE, MAP_SHARED, ph.fd, 0);
        if (fb.map == MAP_FAILED) { fb.writable = 0; fb.map = mmap(NULL, fb.len, PROT_READ, MAP_SHARED, ph.fd, 0); }
        if (fb.map == MAP_FAILED) { perror("map"); fb.map = NULL; close(ph.fd); return 0; }
        fb.fd = ph.fd; fb.id = p.fb_id; fb.w = g.width; fb.h = g.height; fb.pitch = g.pitch; return p.fb_id;
    }
    return 0;
}
static void fb_sync(int start, int write) { struct dma_buf_sync s = { (start ? DMA_BUF_SYNC_START : DMA_BUF_SYNC_END) | (write ? DMA_BUF_SYNC_RW : DMA_BUF_SYNC_READ) }; ioctl(fb.fd, DMA_BUF_IOCTL_SYNC, &s); }
static void grab(unsigned char *blk) { fb_sync(1, 0); blocks_build(fb.map, fb.pitch, blk); fb_sync(0, 0); }

/* ---- the only road to the panel */
static void status(const char *when) {
    char b[600]; int f = open("/sys/class/sepdc/debug/status", O_RDONLY | O_CLOEXEC); if (f < 0) return;
    ssize_t n = read(f, b, sizeof b - 1); close(f); if (n <= 0) return;
    b[n] = 0; for (char *c = b; *c; c++) if (*c == '\n') *c = ' ';
    printf("status %s: %s\n", when, b);
}
static int panel_send(const struct pargs *a, struct psend s) {
    int why = send_check(&s, !access(STOP_FILE, F_OK), now(), free_at);
    if (why) { printf("not sent: %s\n", ps_name[why]); return -1; }
    printf("%s %d,%d %dx%d wave %d %s\n", may_open_ebc(a) ? "send" : "would send", s.r.l, s.r.t, s.r.w, s.r.h, s.wave, s.full ? "full" : "partial");
    if (!may_open_ebc(a)) return 0;
    if (ebc < 0 && (ebc = open("/dev/ebc", O_RDWR | O_CLOEXEC)) < 0) { perror("open ebc"); return -1; }
    struct ebc_update u; memset(&u, 0, sizeof u);
    u.left = s.r.l; u.top = s.r.t; u.width = s.r.w; u.height = s.r.h; u.waveform_mode = s.wave; u.update_mode = s.full; u.update_marker = ++marker; u.temp = 0x1000;
    double t0 = now(); int r = ioctl(ebc, CMD_UPDATE, &u), e = errno; free_at = now() + wave_ceiling(s.wave, s.full);
    printf("  marker %u ret %d%s%s, %.1f ms\n", u.update_marker, r, r < 0 ? " " : "", r < 0 ? strerror(e) : "", (now() - t0) * 1000);
    fflush(stdout); return r < 0 ? -1 : 0;
}
static int wait_free(void) { while (!quit && now() < free_at) nap(20); return quit; }

static void paint_mark(int corner) {
    struct prect n = mark_rect(corner);
    fb_sync(1, 1);
    for (int y = 0; y < MARK; y++) for (int x = 0; x < MARK; x++) {
        struct prect p = natural_to_panel((struct prect){ n.l + x, n.t + y, 1, 1 });
        memset(fb.map + (size_t)p.t * fb.pitch + (size_t)p.l * 4, mark_black(x, y) ? 0 : 255, 4);
        if (mark_black(x, y)) fb.map[(size_t)p.t * fb.pitch + (size_t)p.l * 4 + 3] = 255;
    }
    fb_sync(0, 1);
}

int main(int argc, char **argv) {
    struct pargs a = pargs_parse(argc, (const char *const *)argv);
    if (a.cmd == PC_BAD) { fprintf(stderr, "usage: go103-panel observe SECONDS | send L T W H WAVE MODE | marks | run SECONDS   [--go]\n"); return 2; }
    char model[PROP_VALUE_MAX] = {0};
    if (!__system_property_get("ro.product.vendor.model", model)) __system_property_get("ro.product.vendor.device", model);
    int w = 0, h = 0;   /* the link's own mode is packed (360x1965 here): the composed buffer is what identifies the panel */
    if (drm_open()) return 3;
    crtc_mode(&w, &h);
    if (!live_id() || !mode_is_go103(P_W, (int)fb.h, model)) { fprintf(stderr, "not a Go103, or no single %dx%d buffer on a plane (model '%s'): nothing done. Try: service call SurfaceFlinger 1008 i32 1\n", P_W, P_H, model); return 3; }
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);
    if (may_open_ebc(&a)) {
        int l = open(LOCK_FILE, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (l < 0 || flock(l, LOCK_EX | LOCK_NB)) { fprintf(stderr, "another go103-panel is running\n"); return 4; }
    }
    { int f = open("/dev/urandom", O_RDONLY | O_CLOEXEC); if (f >= 0) { if (read(f, &marker, sizeof marker) < 0) marker = 1; close(f); } marker = (marker & 0xffffff) + 1; }
    if (a.cmd == PC_SEND) { status("before"); int r = panel_send(&a, a.s); wait_free(); status("after"); return r ? 1 : 0; }
    printf("buffer %ux%u pitch %u (%u px)\n", fb.w, fb.h, fb.pitch, fb.pitch / 4);
    if (a.cmd == PC_MARKS) {
        for (int c = 0; c < 4 && !quit; c++) {
            if (!live_id()) return 5;
            if (may_open_ebc(&a)) { if (!fb.writable) { fprintf(stderr, "buffer is read-only\n"); return 6; } paint_mark(c); }
            struct psend s = { natural_to_panel(mark_rect(c)), 2, 0 };
            if (panel_send(&a, s)) return 1;
            wait_free();
        }
        return 0;
    }
    static unsigned char ref[P_BW * P_BH], cur[P_BW * P_BH];
    double t0 = now(), first = 0, last = 0, looked = 0, grab_ms = 0; long flips = 0, looks = 0, sent = 0; uint32_t id = fb.id; struct prect dirty = { 0, 0, 0, 0 };
    grab(ref);
    if (a.cmd == PC_RUN) { struct psend s = { { 0, 0, P_W, P_H }, 2, 1 }; if (panel_send(&a, s)) return 1; sent++; }
    while (!quit && now() - t0 < a.seconds) {
        double t = now(); uint32_t n = live_id();
        if (!n) { nap(100); continue; }
        if (n != id || t - looked >= 0.5) {   /* a new buffer, or now and then: a picture may change inside the same one */
            if (n != id) { flips++; id = n; }
            looked = t; looks++; grab(cur); grab_ms += (now() - t) * 1000;
            struct prect d;
            if (blocks_diff(cur, ref, 1, &d)) {
                if (a.cmd == PC_OBSERVE) printf("%8.3f change %d,%d %dx%d\n", t - t0, d.l, d.t, d.w, d.h);
                memcpy(ref, cur, sizeof ref); dirty = prect_union(dirty, d); last = t; if (first <= 0) first = t;
            }
        }
        if (a.cmd == PC_RUN) {
            if (!access(STOP_FILE, F_OK)) { printf("stopped by %s\n", STOP_FILE); break; }
            int clean = !access(FULL_FILE, F_OK) && now() >= free_at;
            if (clean || follow_due(now(), first, last, free_at)) {
                struct psend s = { clean ? (struct prect){ 0, 0, P_W, P_H } : dirty, 2, clean };
                if (clean) unlink(FULL_FILE);
                if (panel_send(&a, s)) break;
                sent++; first = 0; dirty.w = 0;
            }
        }
        nap(20);
    }
    printf("%ld new buffers, %ld looks, %.1f ms a look, %ld updates\n", flips, looks, looks ? grab_ms / looks : 0, sent);
    fb_drop(); return 0;
}
