// SPDX-License-Identifier: AGPL-3.0-only
/*
 * Guard for the one-shot trial (docs/port-go103/06, N12). Static, Armv8.0; runs before any APEX is there.
 * It writes only to /metadata/go103 and never opens a block device or the partition table.
 *
 *   start    count this start of this build; the third unconfirmed one restarts into EDL
 *   watch    save the kernel log and markers; without `confirm` within LIMIT_S seconds restart into EDL
 *   confirm  the computer says this start is good (adb root; go103-trialguard confirm)
 *   mark X   append a time-stamped line to the log
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#ifdef HOSTTEST
static const char *root_(void) { const char *r = getenv("TG_ROOT"); if (!r) abort(); return r; }
#else
#include <linux/reboot.h>
#include <sys/syscall.h>
#include <sys/system_properties.h>
static const char *root_(void) { return ""; }
#endif

#define STARTS 3
#define LOG_CAP (64 * 1024)
#define KMSG_CAP (768 * 1024)      /* two files are kept; /metadata has about 11 MB free */
#define FREE_MIN (4L << 20)

static char dir[256], okfile[256];

static int secs(const char *name, int dflt) {
#ifdef HOSTTEST
    const char *v = getenv(name);
    if (v) return atoi(v);
#else
    (void)name;
#endif
    return dflt;
}

static double up(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static const char *in(const char *name) { static char p[4][320]; static int i; i = (i + 1) % 4; snprintf(p[i], sizeof p[i], "%s/%s", dir, name); return p[i]; }

static void readline_(const char *p, char *out, size_t n) {
    out[0] = 0;
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    ssize_t r = read(fd, out, n - 1);
    close(fd);
    out[r > 0 ? r : 0] = 0;
    out[strcspn(out, "\r\n")] = 0;
}

static int put(const char *name, const char *text) {
    char tmp[340];
    snprintf(tmp, sizeof tmp, "%s.tmp", in(name));
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    size_t n = strlen(text);
    int ok = write(fd, text, n) == (ssize_t)n && fsync(fd) == 0;
    close(fd);
    if (!ok || rename(tmp, in(name))) { unlink(tmp); return -1; }
    fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) { fsync(fd); close(fd); }
    return 0;
}

static void mark(const char *what) {
    char line[256];
    struct stat st;
    if (!stat(in("log"), &st) && st.st_size > LOG_CAP) rename(in("log"), in("log.old"));
    int n = snprintf(line, sizeof line, "%lld up=%.2f %s\n", (long long)time(NULL), up(), what);
    if (n >= (int)sizeof line) { n = sizeof line - 1; line[n - 1] = '\n'; }
    int fd = open(in("log"), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd < 0) return;
    if (write(fd, line, (size_t)n) == n) fsync(fd);
    close(fd);
}

static void to_edl(const char *why, int through_init) {
    mark(why);
#ifdef HOSTTEST
    char p[300]; snprintf(p, sizeof p, "%s/edl", root_());
    int fd = open(p, O_WRONLY | O_CREAT, 0600); if (fd >= 0) { write(fd, through_init ? "init" : "now", through_init ? 4 : 3); close(fd); }
    exit(0);
#else
    if (through_init) {                      /* /data may be mounted: let init unmount it */
        __system_property_set("sys.powerctl", "reboot,edl");
        sleep(60);
        mark("init did not restart; forcing");
    }
    for (;;) {
        sync();
        syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_RESTART2, "edl");
        sleep(2);
    }
#endif
}

/* Off and on the charger, the bootloader starts init with the charging picture only: nothing would ever confirm that start */
static int charging(void) {
#ifdef HOSTTEST
    char p[300]; snprintf(p, sizeof p, "%s/charging", root_());
    return !access(p, F_OK);
#else
    char v[PROP_VALUE_MAX] = "", w[PROP_VALUE_MAX] = "", go[PROP_VALUE_MAX] = "";
    __system_property_get("ro.bootmode", v); __system_property_get("ro.boot.mode", w); __system_property_get("sys.boot_from_charger_mode", go);
    return (!strcmp(v, "charger") || !strcmp(w, "charger")) && strcmp(go, "1");
#endif
}

static int start(void) {
    char build[128], seen[128], buf[64], p[300];
    snprintf(p, sizeof p, "%s/metadata", root_());
    struct stat a, b;
    char top[300];
    snprintf(top, sizeof top, "%s/", root_());
#ifndef HOSTTEST
    if (stat(p, &a) || stat(top, &b) || a.st_dev == b.st_dev) return 0;   /* /metadata is not mounted: nothing can be counted */
#else
    (void)a; (void)b;
#endif
    if (mkdir(dir, 0700) && errno != EEXIST) return 0;
    snprintf(p, sizeof p, "%s/system/etc/go103-build", root_());
    readline_(p, build, sizeof build);
    readline_(in("build"), seen, sizeof seen);
    int n = 0;
    if (build[0] && !strcmp(build, seen)) {
        readline_(in("starts"), buf, sizeof buf);
        n = atoi(buf);
        if (n < 0 || n > STARTS) n = 0;
    } else {
        put("build", build);
    }
    n++;
    snprintf(buf, sizeof buf, "%d\n", n >= STARTS ? 0 : n);   /* 0: leaving EDL must not lead straight back to EDL */
    put("starts", buf);
    snprintf(p, sizeof p, "start %d of build %s", n, build);
    mark(p);
    if (n >= STARTS) to_edl("third unconfirmed start: EDL", 0);
    return 0;
}

static int watch(void) {
    int limit = secs("TG_LIMIT", 600);
    if (charging()) {                        /* it can go on to a whole start without a restart: that one is counted and watched */
        while (charging()) poll(NULL, 0, 1000);
        start();
    }
    char kpath[300];
    snprintf(kpath, sizeof kpath, "%s/dev/kmsg", root_());
    signal(SIGPIPE, SIG_IGN);
    struct statvfs v;
    int out = -1, in_ = -1;
    if (!statvfs(dir, &v) && (long)(v.f_bavail * v.f_frsize) > FREE_MIN) {
        rename(in("kmsg.txt"), in("kmsg.old.txt"));
        out = open(in("kmsg.txt"), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        in_ = open(kpath, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    } else mark("no kernel log: too little space");
    double t0 = up();
    int confirmed = 0;
    size_t total = 0, synced = 0;
    char rec[8192];
    while (!(confirmed && in_ < 0)) {
        if (!confirmed) {
            if (!access(okfile, F_OK)) { confirmed = 1; mark("confirmed"); }
            else if (up() - t0 > limit) {
                if (out >= 0) fsync(out);
                to_edl("not confirmed in time: EDL", 1);
            }
        }
        if (in_ >= 0) {
            for (;;) {
                ssize_t r = read(in_, rec, sizeof rec);
                if (r < 0 && (errno == EPIPE || errno == EINTR)) continue;   /* EPIPE: records were overwritten */
                if (r <= 0) break;
                if (total + (size_t)r > KMSG_CAP || write(out, rec, (size_t)r) != r) {
                    mark("kernel log full"); fsync(out); close(out); close(in_); in_ = out = -1; break;
                }
                total += (size_t)r;
            }
            if (out >= 0 && total != synced) { fsync(out); synced = total; }   /* the last lines before a crash matter most */
            if (confirmed && in_ >= 0 && up() - t0 > limit) { fsync(out); close(out); close(in_); in_ = out = -1; }
        }
        poll(NULL, 0, 250);
    }
    return 0;
}

static int confirm(void) {
    int fd = open(okfile, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0 || put("starts", "0\n")) { perror("confirm"); return 1; }
    close(fd);
    puts("confirmed");
    return 0;
}

int main(int argc, char **argv) {
    snprintf(dir, sizeof dir, "%s/metadata/go103", root_());
    snprintf(okfile, sizeof okfile, "%s/dev/.go103-confirmed", root_());
    const char *c = argc > 1 ? argv[1] : "";
    if (!strcmp(c, "start")) { alarm(10); return charging() ? 0 : start(); }     /* never hold up init */
    if (!strcmp(c, "watch")) return watch();
    if (!strcmp(c, "confirm")) return confirm();
    if (!strcmp(c, "mark") && argc > 2) { alarm(5); mark(argv[2]); return 0; }
    fputs("usage: go103-trialguard start|watch|confirm|mark TEXT\n", stderr);
    return 2;
}
