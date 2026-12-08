/*
 * crashd - RiderSOS crash detection loop.
 *
 *   crashd [-S] [-c cpumask] [-b budget_us]
 *
 * One SCHED_FIFO thread (prio 60) woken by a 1 kHz QNX timer pulse. Each tick it consumes the
 * new IMU samples and GNSS fixes that imud put in shared memory, runs the detector
 * (common/detect.c) on each one and records how long every sample waited between arriving in
 * imud and being judged. A verdict goes into the shared incident mailbox and a pulse wakes
 * sosd at this thread's priority - no blocking call anywhere in the loop.
 *
 * Restart-safe: after every tick crashd checkpoints its whole detector state and its position
 * in the sample ring into shared memory (two alternating slots). After a kill, watchd starts a
 * new crashd that continues from the checkpoint and processes the samples that arrived in the
 * meantime, so an incident that was being observed is still decided. Without a usable
 * checkpoint (first start, new sensor source, 3 failed restores in a row) it replays the last
 * 4 s of the ring, and reports a crash decided during that replay.
 *
 * -S runs the identical detector as a "shadow" at ordinary priority (12, same as the
 * infotainment stack). It never raises alerts; it exists to show what the same code does
 * without real-time scheduling when the CPU is busy.
 *
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/slog2.h>
#include "../common/rs_common.h"

static rs_shm_t *S;
static uint64_t cps;
static int shadow;
static slog2_buffer_t slog_buf;
static int slog_ok;

static int sos_coid = -1, sos_pid = 0, sos_chid = -1;

static float cyc_us(uint64_t dc)
{
    return (float)((double)dc * 1e6 / (double)cps);
}

/* hand a verdict to sosd: mailbox in shared memory + a pulse at our priority */
static void publish(const det_event_t *ev, uint64_t rx_cyc, uint32_t epoch, int prio, const char *tag)
{
    rs_mail_t *M = &S->mail;
    rs_gps_t g = S->gring[(S->ghead ? S->ghead - 1 : 0) % RS_GRING];
    rs_seq_begin(&M->seq);
    M->id++;
    M->ev = *ev;
    M->sample_rx_cyc = rx_cyc;
    M->epoch = epoch;
    M->lat = g.lat;
    M->lon = g.lon;
    M->gps_acc = g.acc;
    M->gps_fix = g.fix;
    M->decide_cyc = ClockCycles();
    rs_seq_end(&M->seq);
    if (S->sos.pid != sos_pid || S->sos.chid != sos_chid || sos_coid < 0) {
        if (sos_coid >= 0) ConnectDetach(sos_coid);
        sos_pid = S->sos.pid;
        sos_chid = S->sos.chid;
        sos_coid = sos_pid > 0 ? ConnectAttach(0, sos_pid, sos_chid, _NTO_SIDE_CHANNEL, 0) : -1;
    }
    if (sos_coid < 0 || MsgSendPulse(sos_coid, prio, 1, (int)M->id) == -1) {
        /* sosd is down: watchd restarts it and it reads the mailbox on start-up */
        rs_event(S, 3, tag, "sosd unreachable - incident %u parked in the mailbox", M->id);
        if (sos_coid >= 0) { ConnectDetach(sos_coid); sos_coid = -1; }
    }
}

/* the mailbox already holds this incident (same source, same trigger time) */
static int already_reported(const det_event_t *ev, uint32_t epoch)
{
    return S->mail.id != 0 && S->mail.epoch == epoch &&
           fabsf(S->mail.ev.t_trigger - ev->t_trigger) < 1.0f;
}

/*
 * Continue from the checkpoint the previous crashd left in shared memory: same detector state,
 * same position in the sample ring. An incident that was being observed when crashd died is
 * decided by this process as if nothing happened.
 */
static int restore(det_t *d, uint32_t *epoch, uint64_t *rd, uint64_t *gd, uint64_t *gen)
{
    static rs_ckpt_t c[2];
    int ok[2] = { 0, 0 };
    *gen = 0;
    for (int k = 0; k < 2; k++) {
        uint32_t s1 = S->ckpt[k].seq;
        __sync_synchronize();
        memcpy(&c[k], (const void *)&S->ckpt[k], sizeof(c[k]));
        __sync_synchronize();
        ok[k] = !(s1 & 1) && S->ckpt[k].seq == s1 && c[k].valid;
        if (ok[k] && c[k].gen > *gen) *gen = c[k].gen;
    }
    if (S->ckpt_restores >= 3) {
        /* the last restarts all came back from the checkpoint and died again: the saved state
         * may be what kills us. Start clean. */
        rs_event(S, 2, "crashd", "%u restarts from the checkpoint in a row - starting clean", S->ckpt_restores);
        S->ckpt_restores = 0;
        return 0;
    }
    int k = ok[0] && ok[1] ? (c[0].gen > c[1].gen ? 0 : 1) : ok[0] ? 0 : ok[1] ? 1 : -1;
    if (k < 0) return 0;
    const rs_ckpt_t *b = &c[k];
    uint64_t h = S->head, gh = S->ghead;
    if (b->epoch != S->link.epoch || b->rd > h || h - b->rd > RS_RING - 64 || b->gd > gh ||
        b->det.state < DS_CALIB || b->det.state > DS_DOWN || !isfinite(b->det.tilt_deg) ||
        !isfinite(b->det.g_ref[0]) || !isfinite(b->det.amag_mean)) {
        return 0;
    }
    *d = b->det;
    *epoch = b->epoch;
    *rd = b->rd;
    *gd = gh - b->gd > RS_GRING ? gh - RS_GRING : b->gd;
    S->ckpt_restores++;
    S->ckpt_used++;
    return 1;
}

static void slog(const char *fmt, ...)
{
    if (!slog_ok) {
        return;
    }
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    slog2c(slog_buf, 0, SLOG2_INFO, buf);
}

int main(int argc, char **argv)
{
    unsigned cpumask = 0;
    float budget_us = 500.0f;
    int opt;
    while ((opt = getopt(argc, argv, "Sc:b:")) != -1) {
        switch (opt) {
        case 'S': shadow = 1; break;
        case 'c': cpumask = (unsigned)strtoul(optarg, NULL, 0); break;
        case 'b': budget_us = (float)atof(optarg); break;
        default:
            fprintf(stderr, "usage: crashd [-S] [-c cpumask] [-b budget_us]\n");
            return EXIT_FAILURE;
        }
    }
    signal(SIGPIPE, SIG_IGN);
    cps = rt_cycles_per_sec();
    S = rs_attach(0, 5000);
    if (!S) {
        fprintf(stderr, "crashd: shared state not found (start watchd)\n");
        return EXIT_FAILURE;
    }
    const char *tag = shadow ? "shadow" : "crashd";
    rs_det_t *D = shadow ? &S->shadow : &S->det;
    rs_hist_t *H = shadow ? &S->shadow_lat : &S->det_lat;
    rs_proc_t *P = &S->proc[shadow ? PROC_SHADOW : PROC_CRASHD];
    int prio = shadow ? PRIO_SHADOW : PRIO_CRASHD;

    slog2_buffer_set_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.buffer_set_name = shadow ? "crashd_shadow" : "crashd";
    cfg.num_buffers = 1;
    cfg.verbosity_level = SLOG2_INFO;
    cfg.buffer_config[0].buffer_name = "verdicts";
    cfg.buffer_config[0].num_pages = 2;
    slog_ok = slog2_register(&cfg, &slog_buf, 0) == 0;

    /* the shadow time-shares with the infotainment threads (round robin, same priority),
     * which is how an ordinary app would run the same code */
    if (rt_set_sched(shadow ? SCHED_RR : SCHED_FIFO, prio) != 0 || rt_pin(cpumask) != 0) {
        fprintf(stderr, "crashd: cannot set priority/affinity: %s\n", strerror(errno));
    }
    timer_t tid;
    int chid = rt_periodic_pulse(1000000ULL, prio, 1, &tid);
    if (chid < 0) {
        perror("crashd: timer");
        return EXIT_FAILURE;
    }

    static det_t det;
    det_init(&det, NULL);
    uint32_t epoch = S->link.epoch;
    uint64_t rd = S->head, gd = S->ghead;
    uint64_t ck_gen = 0;

    if (!shadow && restore(&det, &epoch, &rd, &gd, &ck_gen)) {
        /* the main loop processes the samples that arrived while no crashd was running */
        rs_event(S, 1, tag, "%s up (prio %d, pid %d): continuing from the checkpoint, state %s, %llu samples to catch up",
                 tag, prio, getpid(), det_state_name(det.state), (unsigned long long)(S->head - rd));
    } else {
        /* cold start: replay the last 4 s of this source from shared memory to learn the mount.
         * A crash or tip-over decided during the replay is real and is reported, unless the
         * mailbox already has it. */
        uint64_t h = S->head;
        uint64_t back = (uint64_t)(4.0f * (S->link.rate_hz > 50.0f ? S->link.rate_hz : 400.0f));
        if (back > RS_RING - 256) back = RS_RING - 256;
        uint64_t from = h > back ? h - back : 0;
        uint64_t gfrom = S->ghead > 8 ? S->ghead - 8 : 0;
        for (uint64_t g = gfrom; g < S->ghead; g++) {
            rs_gps_t *f = &S->gring[g % RS_GRING];
            if (f->epoch == epoch) det_gps(&det, f->t, f->speed, f->fix);
        }
        uint32_t n = 0;
        for (uint64_t i = from; i < h; i++) {
            rs_sample_t *s = &S->ring[i % RS_RING];
            if (s->epoch != epoch) continue;
            det_event_t ev;
            int v = det_step(&det, s->t, s->a, s->w, &ev);
            n++;
            if (!shadow && (v == DV_CRASH || v == DV_TIPOVER) && !already_reported(&ev, epoch)) {
                rs_event(S, 3, tag, "%s found during start-up replay: %s", det_verdict_name(v), ev.reason);
                publish(&ev, s->rx_cyc, epoch, prio, tag);
            }
        }
        rd = h;
        gd = S->ghead;
        rs_event(S, 0, tag, "%s up (prio %d, pid %d): warm start from %u buffered samples, state %s",
                 tag, prio, getpid(), n, det_state_name(det.state));
    }

    rs_seq_begin(&D->seq);
    D->pid = getpid();
    D->chid = chid;
    D->running = 1;
    rs_seq_end(&D->seq);

    uint64_t live_ticks = 0;
    uint64_t prev_tick = 0;
    uint64_t period = cps / 1000;
    float peak_hold = 0.0f;
    double peak_hold_t = 0.0;

    for (;;) {
        /* two wake-ups on one channel: the 1 kHz timer (code 1, the deadline clock) and
         * imud's "samples arrived" pulse (code 2, so a sample is judged immediately) */
        struct _pulse pl;
        if (MsgReceivePulse(chid, &pl, sizeof(pl), NULL) == -1) {
            continue;
        }
        uint64_t wake = ClockCycles();
        int is_tick = pl.code == 1;
        float late = 0.0f;
        if (is_tick) {
            /* jitter = how much longer than 1 ms this tick interval was (no drifting schedule) */
            if (prev_tick) {
                uint64_t iv = wake - prev_tick;
                late = iv > period ? cyc_us(iv - period) : 0.0f;
            }
            prev_tick = wake;
        }

        /* new GNSS fixes first */
        uint64_t gh = S->ghead;
        if (gh - gd > RS_GRING) gd = gh - RS_GRING;
        for (; gd < gh; gd++) {
            rs_gps_t *f = &S->gring[gd % RS_GRING];
            if (f->epoch == epoch) det_gps(&det, f->t, f->speed, f->fix);
        }

        uint64_t h = S->head;
        if (h - rd > RS_RING - 64) {
            uint64_t skip = h - rd - (RS_RING - 64);
            D->lost += skip;
            rd += skip;
        }
        uint32_t budget_n = 512;
        for (; rd < h && budget_n > 0; rd++, budget_n--) {
            rs_sample_t *s = &S->ring[rd % RS_RING];
            if (s->epoch != epoch) {
                epoch = s->epoch;
                det_init(&det, NULL);
                rs_event(S, 0, tag, "new sensor source (epoch %u): calibrating mount", epoch);
            }
            det_event_t ev;
            int v = det_step(&det, s->t, s->a, s->w, &ev);
            uint64_t now = ClockCycles();
            if (S->stall.last_end_cyc > s->rx_cyc && S->stall.last_end_cyc <= now) {
                D->host_delayed++;               /* the wait includes time the VM was frozen */
            } else {
                rs_hist_add(H, cyc_us(now - s->rx_cyc));
            }
            D->processed++;
            if (det.amag_g > peak_hold || s->t - peak_hold_t > 10.0) {
                peak_hold = det.amag_g;
                peak_hold_t = s->t;
            }
            if (v == DV_NONE) {
                continue;
            }
            rs_seq_begin(&D->seq);
            D->last = ev;
            D->last_seq++;
            rs_seq_end(&D->seq);
            slog("%s %s: %s (sev %d)", det_verdict_name(v), det_kind_name(ev.kind), ev.reason, ev.severity);
            if (shadow) {
                continue;
            }
            publish(&ev, s->rx_cyc, s->epoch, prio, tag);
            rs_event(S, v == DV_CRASH ? 3 : v == DV_TIPOVER ? 2 : 0, tag, "%s: %s",
                     det_verdict_name(v), ev.reason);
        }

        uint64_t end = ClockCycles();
        float exec = cyc_us(end - wake);
        rs_seq_begin(&D->seq);
        /* a hypervisor stall that ended during or just before this tick explains lateness that
         * QNX could not have prevented: count it separately instead of hiding it */
        int host = S->stall.last_end_cyc + 2 * period >= wake && S->stall.last_end_cyc != 0;
        if (is_tick) D->ticks++;
        if (exec > budget_us || late > budget_us) {
            if (host) D->host_misses++; else D->misses++;
        }
        if (!host) {
            if (exec > D->tick_max_us) D->tick_max_us = exec;
            if (late > D->jitter_max_us) D->jitter_max_us = late;
        }
        D->state = det.state;
        D->amag_g = det.amag_g;
        D->tilt_deg = det.tilt_deg;
        D->gyro = det.gyro;
        D->speed_kmh = det.speed_kmh;
        D->motion_g = det.motion_g;
        D->peak_g_10s = peak_hold;
        D->lean_deg = det.lean_deg;
        D->pitch_deg = det.pitch_deg;
        D->lean_src = det.lean_src;
        D->axes_ok = det.axes_ok;
        D->n_triggers = det.n_triggers;
        D->n_crash = det.n_crash;
        D->n_tipover = det.n_tipover;
        D->n_reject = det.n_reject;
        D->n_realign = det.n_realign;
        rs_seq_end(&D->seq);
        if (!shadow) {
            /* checkpoint: the alternate slot, so a crash mid-write leaves the other one intact */
            rs_ckpt_t *C = &S->ckpt[(ck_gen + 1) & 1];
            rs_seq_begin(&C->seq);
            C->valid = 1;
            C->gen = ++ck_gen;
            C->epoch = epoch;
            C->rd = rd;
            C->gd = gd;
            C->det = det;
            rs_seq_end(&C->seq);
            if (++live_ticks == 5000) {
                S->ckpt_restores = 0;          /* 5 s of healthy running: the state is good */
            }
        }
        P->hb++;
    }
    return EXIT_SUCCESS;
}
