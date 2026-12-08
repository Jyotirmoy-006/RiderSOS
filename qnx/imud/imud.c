/*
 * imud - RiderSOS sensor link.
 *
 *   imud [-p port]
 *
 * In the product this is the IMU + GNSS driver of the crash-call unit. In the prototype the
 * sensor head is an Android phone (or the ridesim scenario player) that streams over TCP:
 *
 *   phone/sim -> unit
 *     H <phone|sim> <name>                         hello
 *     S <t_ns> <ax> <ay> <az> <gx> <gy> <gz>       IMU sample (m/s^2, rad/s)
 *     G <t_ns> <lat> <lon> <speed m/s> <acc m> <fix>
 *     P <name>|<blood>|<notes>|<contacts>          rider profile
 *     C                                            rider pressed "I'm OK"
 *     X                                            rider pressed SOS
 *     R <seq> <n>                                  phone sent message <seq> to n contacts
 *   unit -> phone
 *     U <state> <remaining> <severity> <kind> <id> <tilt> <g> <kmh> <detstate> <link>|<headline>
 *     D <seq>|<numbers>|<text>                     send this SMS (the phone is the modem)
 *
 * Every sample is stamped with ClockCycles() on arrival and appended to the shared ring, so
 * crashd can report exactly how long a sample waited before it was judged.
 * Only one source feeds the detector: a running scenario (sim) wins over a phone; phones stay
 * connected for alerts either way.
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/neutrino.h>
#include "../common/rs_common.h"

#define MAXC 8

typedef struct {
    int fd;
    int role;                /* 0 unknown, 1 phone, 2 sim */
    char name[40];
    size_t len;
    char buf[8192];
    uint64_t n_samples;
    uint64_t last_sample_ns;
    uint32_t sent_out_seq;
    uint64_t sent_out_ns;
    char peer[32];
} cli_t;

static rs_shm_t *S;
static cli_t C[MAXC];
static int active = -1;          /* client index feeding the detector */
static int64_t base_ns;
static int base_set;
static uint64_t win_start_ns, win_count, last_pkt_ns;
static float win_gap_ms;
static int wake_coid[2] = { -1, -1 }, wake_pid[2], wake_chid[2];
static uint64_t pending_wake;

/* poke crashd (and the shadow) so new samples are judged now, not at the next 1 ms tick */
static void wake_detectors(void)
{
    rs_det_t *d[2] = { &S->det, &S->shadow };
    for (int k = 0; k < 2; k++) {
        if (d[k]->pid <= 0) continue;
        if (wake_coid[k] < 0 || wake_pid[k] != d[k]->pid || wake_chid[k] != d[k]->chid) {
            if (wake_coid[k] >= 0) ConnectDetach(wake_coid[k]);
            wake_pid[k] = d[k]->pid;
            wake_chid[k] = d[k]->chid;
            wake_coid[k] = ConnectAttach(0, wake_pid[k], wake_chid[k], _NTO_SIDE_CHANNEL, 0);
        }
        if (wake_coid[k] >= 0 && MsgSendPulse(wake_coid[k], k == 0 ? PRIO_CRASHD : PRIO_SHADOW, 2, 0) == -1) {
            ConnectDetach(wake_coid[k]);
            wake_coid[k] = -1;
        }
    }
}

static void sos_cmd(const char *cmd)
{
    int fd = open(RS_SOS_DEV, O_WRONLY);
    if (fd < 0) {
        rs_event(S, 3, "imud", "cannot reach /dev/sos for '%s': %s", cmd, strerror(errno));
        return;
    }
    if (write(fd, cmd, strlen(cmd)) < 0 && errno != EALREADY) {
        rs_event(S, 2, "imud", "/dev/sos refused '%s': %s", cmd, strerror(errno));
    }
    close(fd);
}

static void link_update(void)
{
    rs_link_t *L = &S->link;
    int phones = 0;
    for (int i = 0; i < MAXC; i++) if (C[i].fd >= 0 && C[i].role == 1) phones++;
    rs_seq_begin(&L->seq);
    L->phones = phones;
    L->connected = active >= 0;
    L->source = active >= 0 ? C[active].role : 0;
    snprintf(L->device, sizeof(L->device), "%s", active >= 0 ? C[active].name : "-");
    rs_seq_end(&L->seq);
}

static void set_active(int i)
{
    if (i == active) return;
    active = i;
    base_set = 0;
    rs_seq_begin(&S->link.seq);
    S->link.epoch++;
    rs_seq_end(&S->link.seq);
    link_update();
    if (i >= 0) {
        rs_event(S, 1, "imud", "sensor source: %s %s (%s)", C[i].role == 2 ? "scenario" : "phone", C[i].name, C[i].peer);
    } else {
        rs_event(S, 2, "imud", "sensor source lost");
    }
}

static void cli_close(int i)
{
    if (C[i].fd >= 0) close(C[i].fd);
    rs_event(S, 0, "imud", "%s %s disconnected", C[i].role == 2 ? "scenario" : "phone", C[i].name[0] ? C[i].name : C[i].peer);
    memset(&C[i], 0, sizeof(C[i]));
    C[i].fd = -1;
    if (active == i) {
        /* fall back to a phone that is still streaming */
        int best = -1;
        for (int k = 0; k < MAXC; k++) {
            if (C[k].fd >= 0 && C[k].n_samples > 0 && (best < 0 || C[k].last_sample_ns > C[best].last_sample_ns)) best = k;
        }
        active = -2;              /* force epoch change */
        set_active(best);
    }
    link_update();
}

static double conv_t(int64_t ns)
{
    if (!base_set) {
        base_ns = ns;
        base_set = 1;
    }
    return (double)(ns - base_ns) * 1e-9;
}

static int finite3(const float *v, float lim)
{
    for (int i = 0; i < 3; i++) if (!isfinite(v[i]) || fabsf(v[i]) > lim) return 0;
    return 1;
}

static void handle_line(int i, char *line)
{
    cli_t *c = &C[i];
    uint64_t now = rt_now_ns();
    switch (line[0]) {
    case 'H': {
        char role[8] = "", name[40] = "";
        if (sscanf(line + 1, " %7s %39[^\n]", role, name) >= 1) {
            c->role = strcmp(role, "sim") == 0 ? 2 : 1;
            snprintf(c->name, sizeof(c->name), "%s", name[0] ? name : role);
            rs_event(S, 1, "imud", "%s connected: %s (%s)", c->role == 2 ? "scenario player" : "phone", c->name, c->peer);
            if (c->role == 2) set_active(i);          /* a scenario takes over the detector */
            link_update();
        }
        break;
    }
    case 'S': {
        long long ns;
        float a[3], w[3];
        if (sscanf(line + 1, " %lld %f %f %f %f %f %f", &ns, &a[0], &a[1], &a[2], &w[0], &w[1], &w[2]) != 7 ||
            !finite3(a, 600.0f) || !finite3(w, 100.0f)) {
            S->link.bad_lines++;
            return;
        }
        if (c->role == 0) c->role = 1;
        c->n_samples++;
        c->last_sample_ns = now;
        int sim_active = active >= 0 && C[active].role == 2;
        if (active < 0 || (!sim_active && active != i && c->role == 2)) set_active(i);
        else if (active != i && !sim_active && c->role == 1) {
            /* newest phone takes over if the current source went quiet */
            if (now - C[active].last_sample_ns > 1000000000ULL) set_active(i);
        }
        if (active != i) return;
        uint64_t h = S->head;
        rs_sample_t *s = &S->ring[h % RS_RING];
        s->t = conv_t(ns);
        s->rx_cyc = ClockCycles();
        memcpy(s->a, a, sizeof(a));
        memcpy(s->w, w, sizeof(w));
        s->epoch = S->link.epoch;
        __sync_synchronize();
        S->head = h + 1;
        S->link.rx_samples++;
        pending_wake++;
        win_count++;
        if (last_pkt_ns) {
            float gap = (float)(now - last_pkt_ns) / 1e6f;
            if (gap > win_gap_ms) win_gap_ms = gap;
        }
        last_pkt_ns = now;
        S->link.last_rx_ns = now;
        break;
    }
    case 'G': {
        long long ns;
        double lat, lon;
        float sp, acc;
        int fix;
        if (sscanf(line + 1, " %lld %lf %lf %f %f %d", &ns, &lat, &lon, &sp, &acc, &fix) != 6) {
            S->link.bad_lines++;
            return;
        }
        if (active != i) return;
        uint64_t g = S->ghead;
        rs_gps_t *f = &S->gring[g % RS_GRING];
        f->t = conv_t(ns);
        f->lat = lat;
        f->lon = lon;
        f->speed = isfinite(sp) && sp >= 0 ? sp : 0;
        f->acc = acc;
        f->fix = fix && isfinite(sp) && fabs(lat) <= 90 && fabs(lon) <= 180;
        f->epoch = S->link.epoch;
        __sync_synchronize();
        S->ghead = g + 1;
        S->link.rx_gps++;
        break;
    }
    case 'P': {
        char *p = line + 1;
        while (*p == ' ') p++;
        char *f[4] = { p, NULL, NULL, NULL };
        for (int k = 1; k < 4; k++) {
            char *bar = f[k - 1] ? strchr(f[k - 1], '|') : NULL;
            if (bar) { *bar = '\0'; f[k] = bar + 1; }
        }
        rs_link_t *L = &S->link;
        rs_seq_begin(&L->seq);
        snprintf(L->rider, sizeof(L->rider), "%s", f[0] ? f[0] : "");
        snprintf(L->blood, sizeof(L->blood), "%s", f[1] ? f[1] : "");
        snprintf(L->notes, sizeof(L->notes), "%s", f[2] ? f[2] : "");
        /* contacts: digits, +, comma and space only */
        size_t o = 0;
        for (const char *q = f[3] ? f[3] : ""; *q && o + 1 < sizeof(L->contacts); q++) {
            if ((*q >= '0' && *q <= '9') || *q == '+' || *q == ',' || *q == ' ') L->contacts[o++] = *q;
        }
        L->contacts[o] = '\0';
        rs_seq_end(&L->seq);
        rs_event(S, 0, "imud", "rider profile: %s, %d contact number(s)", L->rider,
                 L->contacts[0] ? 1 + (int)(strchr(L->contacts, ',') != NULL) : 0);
        break;
    }
    case 'C':
        sos_cmd("cancel rider");
        break;
    case 'X':
        sos_cmd("sos");
        break;
    case 'R': {
        /* "R seq ok fail total": the phone's final report on an emergency message. ok = recipients the
         * mobile network accepted a message for (not a delivery receipt), fail = recipients that failed */
        unsigned seq;
        int ok, fail, total;
        int got = sscanf(line + 1, " %u %d %d %d", &seq, &ok, &fail, &total);
        if (got == 2) { fail = 0; total = ok; got = 4; }        /* old phones: "R seq n" */
        if (got == 4 && ok >= 0 && fail >= 0 && total >= 0 && total <= 16) {
            char cmd[64];
            snprintf(cmd, sizeof(cmd), "delivered %u %d %d %d", seq, ok, fail, total);
            sos_cmd(cmd);
            c->sent_out_seq = seq;
        }
        break;
    }
    default:
        S->link.bad_lines++;
        break;
    }
}

static void send_all_phones(const char *msg, size_t n, int only)
{
    for (int i = 0; i < MAXC; i++) {
        if (C[i].fd < 0 || C[i].role != 1 || (only >= 0 && i != only)) continue;
        ssize_t w = send(C[i].fd, msg, n, MSG_NOSIGNAL);
        if (w != (ssize_t)n) cli_close(i);
    }
}

static void downlink(void)
{
    rs_sos_t *O = &S->sos;
    rs_det_t *D = &S->det;
    char msg[700];
    int n = snprintf(msg, sizeof(msg), "U %d %.1f %d %d %u %.0f %.2f %.0f %d %d|%s\n",
                     O->state, O->remaining_s, O->severity, O->kind, O->cur_id, D->tilt_deg, D->amag_g,
                     D->speed_kmh, D->state, S->link.connected, O->headline);
    send_all_phones(msg, (size_t)n, -1);
    /* pending message: the phone sends the SMS (it is the unit's cellular modem here) */
    if (O->out_seq != 0 && O->out_delivered != O->out_seq && O->out_to[0]) {
        uint64_t now = rt_now_ns();
        for (int i = 0; i < MAXC; i++) {
            cli_t *c = &C[i];
            if (c->fd < 0 || c->role != 1) continue;
            if (c->sent_out_seq == O->out_seq && now - c->sent_out_ns < 5000000000ULL) continue;
            n = snprintf(msg, sizeof(msg), "D %u|%s|%s\n", O->out_seq, O->out_to, O->out_text);
            c->sent_out_seq = O->out_seq;
            c->sent_out_ns = now;
            send_all_phones(msg, (size_t)n, i);
            rs_event(S, 0, "imud", "message #%u handed to phone %s", O->out_seq, c->name);
        }
    }
}

int main(int argc, char **argv)
{
    int port = 9000, opt;
    while ((opt = getopt(argc, argv, "p:")) != -1) {
        if (opt == 'p') port = atoi(optarg);
    }
    signal(SIGPIPE, SIG_IGN);
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "imud: shared state not found (start watchd)\n");
        return EXIT_FAILURE;
    }
    rt_set_prio(PRIO_IMUD);
    for (int i = 0; i < MAXC; i++) C[i].fd = -1;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (ls < 0 || bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(ls, 8) != 0) {
        perror("imud: listen");
        return EXIT_FAILURE;
    }
    link_update();
    rs_event(S, 0, "imud", "sensor link listening on port %d (prio %d)", port, PRIO_IMUD);
    uint64_t next_down = 0;
    win_start_ns = rt_now_ns();
    for (;;) {
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(ls, &rf);
        int mx = ls;
        for (int i = 0; i < MAXC; i++) {
            if (C[i].fd >= 0) {
                FD_SET(C[i].fd, &rf);
                if (C[i].fd > mx) mx = C[i].fd;
            }
        }
        struct timeval tv = { 0, 50000 };
        int nr = select(mx + 1, &rf, NULL, NULL, &tv);
        if (nr > 0 && FD_ISSET(ls, &rf)) {
            struct sockaddr_in pa;
            socklen_t pl = sizeof(pa);
            int fd = accept(ls, (struct sockaddr *)&pa, &pl);
            if (fd >= 0) {
                int slot = -1;
                for (int i = 0; i < MAXC && slot < 0; i++) if (C[i].fd < 0) slot = i;
                if (slot < 0) {
                    close(fd);
                } else {
                    memset(&C[slot], 0, sizeof(C[slot]));
                    C[slot].fd = fd;
                    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                    snprintf(C[slot].peer, sizeof(C[slot].peer), "%s:%u", inet_ntoa(pa.sin_addr), ntohs(pa.sin_port));
                }
            }
        }
        for (int i = 0; nr > 0 && i < MAXC; i++) {
            cli_t *c = &C[i];
            if (c->fd < 0 || !FD_ISSET(c->fd, &rf)) continue;
            ssize_t r = read(c->fd, c->buf + c->len, sizeof(c->buf) - 1 - c->len);
            if (r <= 0) {
                cli_close(i);
                continue;
            }
            S->link.rx_bytes += (uint64_t)r;
            c->len += (size_t)r;
            c->buf[c->len] = '\0';
            char *start = c->buf, *nl;
            while ((nl = memchr(start, '\n', c->len - (size_t)(start - c->buf))) != NULL) {
                *nl = '\0';
                if (nl > start && nl[-1] == '\r') nl[-1] = '\0';
                if (*start) handle_line(i, start);
                if (C[i].fd < 0) break;
                start = nl + 1;
            }
            if (pending_wake) { wake_detectors(); pending_wake = 0; }
            if (C[i].fd < 0) continue;
            size_t rest = c->len - (size_t)(start - c->buf);
            memmove(c->buf, start, rest);
            c->len = rest;
            if (c->len >= sizeof(c->buf) - 1) c->len = 0;      /* garbage without newlines */
        }
        uint64_t now = rt_now_ns();
        if (now - win_start_ns >= 1000000000ULL) {
            rs_seq_begin(&S->link.seq);
            S->link.rate_hz = (float)win_count * 1e9f / (float)(now - win_start_ns);
            S->link.link_gap_ms = win_gap_ms;
            rs_seq_end(&S->link.seq);
            win_count = 0;
            win_gap_ms = 0;
            win_start_ns = now;
            if (active >= 0 && now - C[active].last_sample_ns > 3000000000ULL && C[active].n_samples > 0) {
                rs_event(S, 2, "imud", "no samples from %s for 3 s", C[active].name);
                C[active].n_samples = 0;
                set_active(-1);
            }
        }
        if (now >= next_down) {
            next_down = now + 250000000ULL;
            downlink();
        }
        S->proc[PROC_IMUD].hb++;
    }
    return EXIT_SUCCESS;
}
