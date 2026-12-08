/*
 * webd - RiderSOS unit console (low priority web front end, prio 20).
 *
 *   GET  /                    console page (www/index.html); other www files by name
 *   GET  /events              Server-Sent Events, 10 frames/s, JSON from shared memory
 *   GET  /api/status          same text as: cat /dev/sos
 *   GET  /api/outbox          pending message for an SMS / cloud gateway: seq \n to \n text
 *   GET  /api/incident/<name> black-box CSV or .sha256 from /data/ridersos/incidents
 *   POST /api/cmd             one command line (see do_cmd)
 *
 * webd only reads shared memory and writes /dev/sos, so a browser can never delay the crash
 * path; demo controls (scenario injection, load, fault injection) live here, not in sosd.
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include "../common/rs_common.h"
#include "../common/sim.h"

extern char **environ;

#define MAXCLI 16
typedef struct {
    int fd, sse;
    uint64_t ev_seen;
    size_t rlen;
    char rbuf[8192];
} client_t;

static client_t cli[MAXCLI];
static rs_shm_t *S;
static char wwwdir[200] = RS_DATA "/www";
static char bindir[200] = RS_DATA "/bin";
static pid_t sim_pid, lab_pid;
static char sim_name[24];
static uint64_t scan_head;
static unsigned course_seq;

/* The scenario's real course (what the simulated bike does, 10 Hz), written to the www folder
 * so the console can draw the road it rides and place the bike on it by sensor time. */
static void write_course(int scn, unsigned seed)
{
    static sim_t s;
    sim_init(&s, scn, seed);
    if (s.t_event > 15.0 && s.t_event < 1e8) {          /* same quick shift as ridesim -q */
        double shift = s.t_event - 15.0;
        s.t_event -= shift;
        s.t_end -= shift;
    }
    char path[260];
    snprintf(path, sizeof(path), "%s/course.json", wwwdir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    course_seq++;
    fprintf(f, "{\"seq\":%u,\"scn\":\"%s\",\"seed\":%u,\"event\":%.2f,\"pts\":[", course_seq, sim_info(scn)->id, seed, s.t_event);
    double lat0 = s.lat, lon0 = s.lon, next = 0.0;
    int first = 1;
    sim_out_t o;
    while (sim_next(&s, &o)) {
        if (s.t < next) continue;
        next += 0.1;
        double x = (s.lon - lon0) * 111320.0 * 0.974, y = (s.lat - lat0) * 111320.0;
        float lean = (s.mode == 0 ? s.phi : s.mode == 1 ? s.rho : 0.0f) * 57.29578f;
        fprintf(f, "%s[%.2f,%.2f,%.2f,%.4f,%.1f,%d,%.2f]", first ? "" : ",", s.t, x, y, s.heading, lean, s.mode, s.v);
        first = 0;
    }
    fprintf(f, "]}\n");
    fclose(f);
}
static float frame_amax;

static int write_all(int fd, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

static void reply(int fd, const char *status, const char *ctype, const char *body, size_t blen)
{
    char hdr[256];
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-cache\r\nConnection: close\r\n\r\n", status, ctype, blen);
    write_all(fd, hdr, (size_t)n);
    if (blen) write_all(fd, body, blen);
}

static int safe_name(const char *s)
{
    if (!s[0] || s[0] == '.' || strlen(s) > 80) return 0;
    for (const char *p = s; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') ||
              *p == '_' || *p == '-' || *p == '.')) return 0;
    }
    return 1;
}

static const char *ctype_of(const char *name)
{
    const char *d = strrchr(name, '.');
    if (!d) return "application/octet-stream";
    if (!strcmp(d, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(d, ".js")) return "text/javascript; charset=utf-8";
    if (!strcmp(d, ".css")) return "text/css; charset=utf-8";
    if (!strcmp(d, ".json")) return "application/json";
    if (!strcmp(d, ".png")) return "image/png";
    if (!strcmp(d, ".jpg")) return "image/jpeg";
    if (!strcmp(d, ".hdr")) return "application/octet-stream";
    if (!strcmp(d, ".svg")) return "image/svg+xml";
    if (!strcmp(d, ".csv") || !strcmp(d, ".sha256") || !strcmp(d, ".txt")) return "text/plain; charset=utf-8";
    if (!strcmp(d, ".woff2")) return "font/woff2";
    if (!strcmp(d, ".glb")) return "model/gltf-binary";
    return "application/octet-stream";
}

static void serve_path(int fd, const char *dir, const char *name)
{
    char path[400];
    if (!safe_name(name)) {
        reply(fd, "404 Not Found", "text/plain", "not found\n", 10);
        return;
    }
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    int f = open(path, O_RDONLY);
    struct stat sb;
    if (f < 0 || fstat(f, &sb) != 0 || sb.st_size > 8 * 1024 * 1024) {
        if (f >= 0) close(f);
        reply(fd, "404 Not Found", "text/plain", "not found\n", 10);
        return;
    }
    char *buf = malloc((size_t)sb.st_size + 1);
    ssize_t r = buf ? read(f, buf, (size_t)sb.st_size) : -1;
    close(f);
    if (r < 0) {
        free(buf);
        reply(fd, "500 Internal Server Error", "text/plain", "read error\n", 11);
        return;
    }
    reply(fd, "200 OK", ctype_of(name), buf, (size_t)r);
    free(buf);
}

static pid_t spawn_low(const char *bin, char *const extra[], int prio)
{
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", bindir, bin);
    char *argv[12];
    int n = 0;
    argv[n++] = path;
    for (int i = 0; extra && extra[i] && n < 11; i++) argv[n++] = extra[i];
    argv[n] = NULL;
    posix_spawnattr_t a;
    posix_spawnattr_init(&a);
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = prio;
    posix_spawnattr_setschedpolicy(&a, SCHED_RR);
    posix_spawnattr_setschedparam(&a, &sp);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSCHEDULER | POSIX_SPAWN_SETSCHEDPARAM);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, path, NULL, &a, argv, environ);
    posix_spawnattr_destroy(&a);
    return rc == 0 ? pid : -1;
}

static int sos_write(const char *cmd)
{
    int d = open(RS_SOS_DEV, O_WRONLY);
    if (d < 0) return errno;
    int rc = write(d, cmd, strlen(cmd)) == (ssize_t)strlen(cmd) ? 0 : errno;
    close(d);
    return rc;
}

static const char *pname[PROC_N] = { "imud", "crashd", "sosd", "webd", "infod", "shadow" };

static void do_cmd(int fd, const char *body, size_t len)
{
    char line[96], a[32] = "";
    int v = 0;
    if (len == 0 || len >= sizeof(line)) {
        reply(fd, "400 Bad Request", "text/plain", "bad command\n", 12);
        return;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)body[i];
        if (ch < 0x20 || ch > 0x7e) {
            reply(fd, "400 Bad Request", "text/plain", "bad command\n", 12);
            return;
        }
        line[i] = (char)ch;
    }
    line[len] = '\0';
    int rc = 0;
    if (!strncmp(line, "cancel", 6) || !strncmp(line, "resolve", 7) || !strcmp(line, "sos") ||
        sscanf(line, "countdown %d", &v) == 1) {
        rc = sos_write(!strcmp(line, "cancel") ? "cancel desk" : line);
    } else if (sscanf(line, "inject %31s", a) == 1) {
        if (sim_find(a) < 0) { rc = EINVAL; }
        else {
            if (sim_pid > 0) kill(sim_pid, SIGKILL);
            static unsigned seed_n;
            unsigned seed = (unsigned)time(NULL) * 2654435761u + ++seed_n;
            char sb[16];
            snprintf(sb, sizeof(sb), "%u", seed);
            write_course(sim_find(a), seed);
            char *extra[] = { "-q", "-r", sb, "-s", a, NULL };
            sim_pid = spawn_low("ridesim", extra, 15);
            snprintf(sim_name, sizeof(sim_name), "%s", a);
            rc = sim_pid > 0 ? 0 : EIO;
            rs_event(S, 0, "webd", "scenario '%s' started (%s)", a, sim_info(sim_find(a))->title);
        }
    } else if (!strcmp(line, "stop")) {
        if (sim_pid > 0) kill(sim_pid, SIGKILL);
    } else if (sscanf(line, "load %d", &v) == 1 && v >= 0 && v <= 100) {
        S->info.load_pct = v;
        rs_event(S, v ? 2 : 0, "webd", "infotainment load set to %d%% on every core", v);
    } else if (!strcmp(line, "crash infod")) {
        S->info.crash_req = 1;
    } else if (!strcmp(line, "hang infod")) {
        S->info.hang_req = 1;
    } else if (sscanf(line, "kill %31s", a) == 1) {
        int k = -1;
        for (int i = 0; i < PROC_N; i++) if (!strcmp(a, pname[i])) k = i;
        if (k < 0 || k == 3 || S->proc[k].pid <= 0) rc = ESRCH;
        else {
            rs_event(S, 3, "webd", "operator: kill -9 %s (pid %d)", a, S->proc[k].pid);
            kill(S->proc[k].pid, SIGKILL);
        }
    } else if (sscanf(line, "lab %d", &v) == 1 && v >= 10 && v <= 2000) {
        if (lab_pid > 0) rc = EBUSY;
        else {
            char nbuf[12], jbuf[260];
            snprintf(nbuf, sizeof(nbuf), "%d", v);
            snprintf(jbuf, sizeof(jbuf), "%s/lab.json", wwwdir);
            char *extra[] = { "-n", nbuf, "-j", jbuf, NULL };
            lab_pid = spawn_low("crashlab", extra, 10);
            rs_event(S, 0, "webd", "Crash Lab started: %d randomised runs per scenario (prio 10)", v);
        }
    } else if (!strcmp(line, "reset stats")) {
        memset(&S->det_lat, 0, sizeof(S->det_lat));
        memset(&S->shadow_lat, 0, sizeof(S->shadow_lat));
        S->det.tick_max_us = S->det.jitter_max_us = 0;
        S->shadow.tick_max_us = S->shadow.jitter_max_us = 0;
        S->det.misses = S->shadow.misses = 0;
        S->det.host_misses = S->shadow.host_misses = 0;
        S->det.host_delayed = S->shadow.host_delayed = 0;
        memset(&S->stall, 0, sizeof(S->stall));
        rs_event(S, 0, "webd", "timing statistics reset");
    } else {
        rc = EINVAL;
    }
    if (rc) {
        const char *e = strerror(rc);
        reply(fd, "409 Conflict", "text/plain", e, strlen(e));
    } else {
        reply(fd, "200 OK", "text/plain", "ok\n", 3);
    }
}

static void do_status(int fd)
{
    char buf[1200];
    int d = open(RS_SOS_DEV, O_RDONLY);
    ssize_t n = d >= 0 ? read(d, buf, sizeof(buf)) : -1;
    if (d >= 0) close(d);
    if (n < 0) {
        reply(fd, "503 Service Unavailable", "text/plain", "sosd not running\n", 17);
        return;
    }
    reply(fd, "200 OK", "text/plain", buf, (size_t)n);
}

static void do_outbox(int fd)
{
    char buf[700];
    int n = snprintf(buf, sizeof(buf), "%u\n%s\n%s\n", S->sos.out_seq, S->sos.out_to, S->sos.out_text);
    reply(fd, "200 OK", "text/plain; charset=utf-8", buf, (size_t)n);
}

static const char *find_header(const char *buf, const char *end, const char *name)
{
    size_t nl = strlen(name);
    for (const char *p = buf; p + nl <= end; p++) {
        size_t i = 0;
        while (i < nl) {
            char x = p[i];
            if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
            if (x != name[i]) break;
            i++;
        }
        if (i == nl) return p + nl;
    }
    return NULL;
}

static int handle_request(client_t *c)
{
    char *end = strstr(c->rbuf, "\r\n\r\n");
    if (!end) return 2;
    char method[8] = "", path[160] = "";
    sscanf(c->rbuf, "%7s %159s", method, path);
    char *q = strchr(path, '?');
    if (q) *q = '\0';
    size_t hlen = (size_t)(end + 4 - c->rbuf);
    if (!strcmp(method, "GET")) {
        if (!strcmp(path, "/") || !strcmp(path, "/index.html")) {
            serve_path(c->fd, wwwdir, "index.html");
        } else if (!strcmp(path, "/events")) {
            const char *h = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                            "Cache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n";
            write_all(c->fd, h, strlen(h));
            c->sse = 1;
            c->ev_seen = S->ev_head > 30 ? S->ev_head - 30 : 0;
            fcntl(c->fd, F_SETFL, fcntl(c->fd, F_GETFL) | O_NONBLOCK);
            return 1;
        } else if (!strcmp(path, "/api/status")) {
            do_status(c->fd);
        } else if (!strcmp(path, "/api/outbox")) {
            do_outbox(c->fd);
        } else if (!strncmp(path, "/api/incident/", 14)) {
            serve_path(c->fd, RS_DATA "/incidents", path + 14);
        } else if (!strncmp(path, "/assets/", 8) && !strchr(path + 8, '/')) {
            char adir[260];
            snprintf(adir, sizeof(adir), "%s/assets", wwwdir);
            serve_path(c->fd, adir, path + 8);
        } else if (path[0] == '/' && !strchr(path + 1, '/')) {
            serve_path(c->fd, wwwdir, path + 1);
        } else {
            reply(c->fd, "404 Not Found", "text/plain", "not found\n", 10);
        }
        return 0;
    }
    if (!strcmp(method, "POST") && !strcmp(path, "/api/cmd")) {
        size_t clen = 0;
        const char *cl = find_header(c->rbuf, end, "content-length:");
        if (cl) clen = (size_t)strtoul(cl, NULL, 10);
        if (clen > sizeof(c->rbuf) - hlen - 1) {
            reply(c->fd, "413 Payload Too Large", "text/plain", "too large\n", 10);
            return 0;
        }
        if (c->rlen < hlen + clen) return 2;
        do_cmd(c->fd, c->rbuf + hlen, clen);
        return 0;
    }
    reply(c->fd, "405 Method Not Allowed", "text/plain", "no\n", 3);
    return 0;
}

/* ------------------------------------------------------------------ JSON frame */
static size_t jstr(char *o, size_t cap, const char *s, size_t maxlen)
{
    size_t n = 0;
    if (cap < 3) return 0;
    o[n++] = '"';
    for (size_t i = 0; i < maxlen && s[i] && n + 8 < cap; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '"' || ch == '\\') { o[n++] = '\\'; o[n++] = (char)ch; }
        else if (ch < 0x20) n += (size_t)snprintf(o + n, cap - n, "\\u%04x", ch);
        else o[n++] = (char)ch;
    }
    o[n++] = '"';
    o[n] = '\0';
    return n;
}

#define J(...) (n += (size_t)snprintf(o + n, cap > n ? cap - n : 0, __VA_ARGS__))
#define JS(s) (n += jstr(o + n, cap > n ? cap - n : 0, (s), sizeof(s)))

static void read_seq(const volatile uint32_t *seq, void *dst, const volatile void *src, size_t sz)
{
    for (int i = 0; i < 50; i++) {
        uint32_t s1 = *seq;
        if (s1 & 1) continue;
        __sync_synchronize();
        memcpy(dst, (const void *)src, sz);
        __sync_synchronize();
        if (*seq == s1) return;
    }
}

static size_t det_json(char *o, size_t cap, const rs_det_t *d, const rs_hist_t *h)
{
    size_t n = 0;
    J("{\"st\":%d,\"run\":%d,\"pid\":%d,\"a\":%.3f,\"tilt\":%.1f,\"gyro\":%.2f,\"kmh\":%.1f,\"mot\":%.3f,"
      "\"peak\":%.2f,\"proc\":%llu,\"ticks\":%llu,\"miss\":%llu,\"lost\":%llu,\"tmax\":%.1f,\"jit\":%.1f,"
      "\"trig\":%u,\"crash\":%u,\"tip\":%u,\"rej\":%u,\"p50\":%.0f,\"p99\":%.0f,\"p999\":%.0f,\"max\":%.0f,\"n\":%llu,\"last\":%.0f,"
      "\"hmiss\":%llu,\"hdel\":%llu,\"lean\":%.1f,\"pitch\":%.1f,\"lsrc\":%d,\"axes\":%d,\"realign\":%u}",
      d->state, d->running, d->pid, d->amag_g, d->tilt_deg, d->gyro, d->speed_kmh, d->motion_g, d->peak_g_10s,
      (unsigned long long)d->processed, (unsigned long long)d->ticks, (unsigned long long)d->misses,
      (unsigned long long)d->lost, d->tick_max_us, d->jitter_max_us, d->n_triggers, d->n_crash, d->n_tipover,
      d->n_reject, rs_hist_pct(h, 0.5), rs_hist_pct(h, 0.99), rs_hist_pct(h, 0.999), h->max_us,
      (unsigned long long)h->n, h->last_us, (unsigned long long)d->host_misses, (unsigned long long)d->host_delayed,
      d->lean_deg, d->pitch_deg, d->lean_src, d->axes_ok, d->n_realign);
    return n;
}

static void scan_samples(void)
{
    uint64_t h = S->head;
    if (h - scan_head > 4000) scan_head = h - 4000;
    float m = 0;
    for (; scan_head < h; scan_head++) {
        const rs_sample_t *s = &S->ring[scan_head % RS_RING];
        float a = sqrtf(s->a[0] * s->a[0] + s->a[1] * s->a[1] + s->a[2] * s->a[2]) / DET_G;
        if (a > m) m = a;
    }
    frame_amax = m;
}

static size_t build_frame(char *o, size_t cap, uint64_t *ev_seen)
{
    size_t n = 0;
    rs_link_t L;
    rs_det_t D, H;
    static rs_sos_t O;
    read_seq(&S->link.seq, &L, &S->link, sizeof(L));
    read_seq(&S->det.seq, &D, &S->det, sizeof(D));
    read_seq(&S->shadow.seq, &H, &S->shadow, sizeof(H));
    read_seq(&S->sos.seq, &O, &S->sos, sizeof(O));
    rs_gps_t g = S->gring[(S->ghead ? S->ghead - 1 : 0) % RS_GRING];
    double up = (double)(rt_now_ns() - S->boot_ns) / 1e9;
    J("data: {\"tw\":%.3f,\"up\":%.1f,\"amax\":%.3f,\"link\":{\"c\":%d,\"src\":%d,\"dev\":", rs_wall(), up, frame_amax,
      L.connected, L.source);
    JS(L.device);
    J(",\"hz\":%.0f,\"gap\":%.1f,\"ph\":%d,\"rx\":%llu,\"gps\":%llu,\"bad\":%llu,\"rider\":", L.rate_hz, L.link_gap_ms,
      L.phones, (unsigned long long)L.rx_samples, (unsigned long long)L.rx_gps, (unsigned long long)L.bad_lines);
    JS(L.rider);
    J(",\"blood\":");
    JS(L.blood);
    J(",\"contacts\":");
    JS(L.contacts);
    J("},\"gps\":{\"fix\":%d,\"lat\":%.6f,\"lon\":%.6f,\"kmh\":%.1f,\"acc\":%.0f},", g.fix, g.lat, g.lon, g.speed * 3.6f, g.acc);
    J("\"det\":");
    n += det_json(o + n, cap - n, &D, &S->det_lat);
    J(",\"sh\":");
    n += det_json(o + n, cap - n, &H, &S->shadow_lat);
    J(",\"sos\":{\"st\":%d,\"rem\":%.1f,\"cd\":%d,\"sev\":%d,\"kind\":%d,\"id\":%u,\"oseq\":%u,\"odel\":%u,\"osent\":%d,\"ofail\":%d,\"otot\":%d,"
      "\"last\":%.0f,\"smax\":%.0f,\"auto\":%u,\"ckpt\":%u,\"head\":", O.state, O.remaining_s, O.countdown_s, O.severity,
      O.kind, O.cur_id, O.out_seq, O.out_delivered, O.out_sent_count, O.out_failed, O.out_total, O.last_sos_us, O.sos_lat.max_us,
      O.auto_cancels, S->ckpt_used);
    JS(O.headline);
    J(",\"oto\":");
    JS(O.out_to);
    J(",\"otext\":");
    JS(O.out_text);
    J("},\"inc\":[");
    uint32_t cnt = O.n_inc < RS_INCIDENTS ? O.n_inc : RS_INCIDENTS;
    for (uint32_t k = 0; k < cnt; k++) {
        const rs_incident_t *I = &O.inc[(O.n_inc - 1 - k) % RS_INCIDENTS];
        J("%s{\"id\":%u,\"v\":%d,\"k\":%d,\"sev\":%d,\"out\":%d,\"tw\":%.0f,\"kmh\":%.0f,\"g\":%.1f,\"lat\":%.5f,\"lon\":%.5f,"
          "\"td\":%.0f,\"ts\":%.0f,\"side\":%d,\"why\":", k ? "," : "", I->id, I->verdict, I->kind, I->severity, I->outcome, I->t_wall,
          I->speed_kmh, I->peak_g, I->lat, I->lon, I->t_detect_us, I->t_sos_us, I->side);
        JS(I->reason);
        J(",\"file\":");
        JS(I->file);
        J(",\"hash\":");
        JS(I->hash);
        J("}");
    }
    J("],\"proc\":[");
    for (int i = 0; i < PROC_N; i++) {
        const rs_proc_t *P = &S->proc[i];
        J("%s{\"n\":\"%s\",\"pid\":%d,\"rs\":%u,\"ms\":%.1f,\"al\":%d}", i ? "," : "", pname[i], P->pid, P->restarts,
          P->restart_ms, P->alive);
    }
    J("],\"stall\":{\"n\":%llu,\"worst\":%.1f,\"last\":%.1f,\"tw\":%.0f},", (unsigned long long)S->stall.count, S->stall.worst_ms, S->stall.last_ms, S->stall.last_wall);
    J("\"info\":{\"load\":%d,\"fps\":%.0f,\"late\":%.0f,\"thr\":%d},\"sim\":", S->info.load_pct, S->info.fps, S->info.late_pct, S->info.threads);
    JS(sim_name);
    const rs_sample_t *ls = &S->ring[(S->head ? S->head - 1 : 0) % RS_RING];
    J(",\"simrun\":%d,\"lab\":%d,\"course\":%u,\"st\":%.3f,\"ep\":%u,\"ev\":[", sim_pid > 0, lab_pid > 0, course_seq, ls->t, ls->epoch);
    uint64_t head = S->ev_head, from = *ev_seen;
    if (head - from > 30) from = head - 30;
    int first = 1;
    for (uint64_t i = from; i < head && n + 400 < cap; i++) {
        rs_event_t e;
        memcpy(&e, (const void *)&S->ev[i % RS_EVENTS], sizeof(e));
        if (e.seq != i + 1) continue;
        J("%s{\"s\":%llu,\"t\":%.3f,\"l\":%d,\"src\":", first ? "" : ",", (unsigned long long)e.seq, e.t_wall, e.level);
        JS(e.src);
        J(",\"m\":");
        JS(e.text);
        J("}");
        first = 0;
    }
    *ev_seen = head;
    J("]}\n\n");
    return n;
}

static void cli_close(client_t *c)
{
    if (c->fd >= 0) close(c->fd);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
}

int main(int argc, char **argv)
{
    int port = 8080, opt;
    while ((opt = getopt(argc, argv, "p:w:b:")) != -1) {
        if (opt == 'p') port = atoi(optarg);
        if (opt == 'w') snprintf(wwwdir, sizeof(wwwdir), "%s", optarg);
        if (opt == 'b') snprintf(bindir, sizeof(bindir), "%s", optarg);
    }
    signal(SIGPIPE, SIG_IGN);
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "webd: shared state not found\n");
        return EXIT_FAILURE;
    }
    rt_set_prio(PRIO_WEBD);
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (ls < 0 || bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(ls, 16) != 0) {
        perror("webd: listen");
        return EXIT_FAILURE;
    }
    for (int i = 0; i < MAXCLI; i++) cli[i].fd = -1;
    scan_head = S->head;
    rs_event(S, 0, "webd", "console on port %d (prio %d)", port, PRIO_WEBD);
    static char frame[48 * 1024];
    uint64_t next_ns = rt_now_ns();
    for (;;) {
        /* reap ridesim / crashlab */
        int st;
        pid_t p;
        while ((p = waitpid(-1, &st, WNOHANG)) > 0) {
            if (p == sim_pid) { sim_pid = 0; rs_event(S, 0, "webd", "scenario '%s' finished", sim_name); }
            if (p == lab_pid) { lab_pid = 0; rs_event(S, 1, "webd", "Crash Lab finished - results in the Lab tab"); }
        }
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(ls, &rf);
        int maxfd = ls;
        for (int i = 0; i < MAXCLI; i++) {
            if (cli[i].fd >= 0 && !cli[i].sse) {
                FD_SET(cli[i].fd, &rf);
                if (cli[i].fd > maxfd) maxfd = cli[i].fd;
            }
        }
        uint64_t now = rt_now_ns();
        uint64_t wait_ns = next_ns > now ? next_ns - now : 0;
        struct timeval tv = { (time_t)(wait_ns / 1000000000ULL), (long)((wait_ns % 1000000000ULL) / 1000) };
        int nr = select(maxfd + 1, &rf, NULL, NULL, &tv);
        if (nr > 0 && FD_ISSET(ls, &rf)) {
            int cfd = accept(ls, NULL, NULL);
            if (cfd >= 0) {
                int placed = 0;
                for (int i = 0; i < MAXCLI && !placed; i++) {
                    if (cli[i].fd < 0) {
                        memset(&cli[i], 0, sizeof(cli[i]));
                        cli[i].fd = cfd;
                        placed = 1;
                    }
                }
                if (!placed) close(cfd);
            }
        }
        for (int i = 0; nr > 0 && i < MAXCLI; i++) {
            client_t *c = &cli[i];
            if (c->fd < 0 || c->sse || !FD_ISSET(c->fd, &rf)) continue;
            ssize_t r = read(c->fd, c->rbuf + c->rlen, sizeof(c->rbuf) - 1 - c->rlen);
            if (r <= 0) { cli_close(c); continue; }
            c->rlen += (size_t)r;
            c->rbuf[c->rlen] = '\0';
            int res = handle_request(c);
            if (res == 0 || (res == 2 && c->rlen >= sizeof(c->rbuf) - 1)) cli_close(c);
        }
        now = rt_now_ns();
        if (now >= next_ns) {
            next_ns = now + 100000000ULL;     /* 10 frames per second */
            scan_samples();
            for (int i = 0; i < MAXCLI; i++) {
                client_t *c = &cli[i];
                if (c->fd < 0 || !c->sse) continue;
                size_t n = build_frame(frame, sizeof(frame), &c->ev_seen);
                if (n >= sizeof(frame)) n = sizeof(frame) - 1;
                ssize_t w = write(c->fd, frame, n);
                if (w != (ssize_t)n) cli_close(c);
            }
            S->proc[PROC_WEBD].hb++;
        }
    }
    return EXIT_SUCCESS;
}
