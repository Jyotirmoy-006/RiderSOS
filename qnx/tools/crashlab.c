/*
 * crashlab - accuracy and timing test of the RiderSOS detector on randomised rides.
 *
 *   crashlab [-n runs_per_scenario] [-s scenario] [-j out.json] [-v]
 *
 * Every run draws a new seed: speed, lean, impact, mounting orientation, sample rate, sensor
 * range, noise and GNSS lag all change. The detector is the exact object file crashd uses.
 * Timing: every det_step() call is measured with ClockCycles() and reported as the worst case
 * and p99.9 per sample, which is the compute budget the 1 kHz loop must hold.
 *
 * SPDX-License-Identifier: MIT
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#endif
#include "../common/detect.h"
#include "../common/sim.h"

static uint64_t cyc(void)
{
#ifdef __QNX__
    return ClockCycles();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}
static double cps(void)
{
#ifdef __QNX__
    return (double)SYSPAGE_ENTRY(qtime)->cycles_per_sec;
#else
    return 1e9;
#endif
}

#define HBINS 2000          /* 0.1 us bins up to 200 us */
static uint64_t hist[HBINS + 1];

typedef struct {
    int runs, pass, alerts, notifies, rejects;
    double sum_decide, max_decide;    /* s from trigger to verdict (alerts only) */
    int kinds[DK_MOUNT + 1];
} res_t;

static double pct(double p, uint64_t total)
{
    uint64_t want = (uint64_t)(p * (double)total), acc = 0;
    for (int i = 0; i <= HBINS; i++) {
        acc += hist[i];
        if (acc >= want) {
            return i * 0.1;
        }
    }
    return HBINS * 0.1;
}

int main(int argc, char **argv)
{
    int n = 200, verbose = 0, only = -1, opt;
    const char *jpath = NULL;
    while ((opt = getopt(argc, argv, "n:s:j:v")) != -1) {
        switch (opt) {
        case 'n': n = atoi(optarg); break;
        case 's': only = sim_find(optarg); if (only < 0) { fprintf(stderr, "unknown scenario %s\n", optarg); return 1; } break;
        case 'j': jpath = optarg; break;
        case 'v': verbose = 1; break;
        default:
            fprintf(stderr, "usage: crashlab [-n runs] [-s scenario] [-j out.json] [-v]\n");
            return 1;
        }
    }
    if (n < 1) n = 1;
    double cs = cps();
    res_t R[SC_COUNT];
    memset(R, 0, sizeof(R));
    uint64_t steps = 0, worst = 0;
    double lean_se = 0.0, lean_max = 0.0;      /* lean estimate vs model truth while riding */
    uint64_t lean_n = 0;
    int side_ok = 0, side_n = 0, side_unknown = 0;
    static int sc_side[SC_COUNT][3];            /* ok, wrong, unknown */
    static double sc_lse[SC_COUNT], sc_lmax[SC_COUNT];
static int sc_realign[SC_COUNT];             /* runs in which the mount was learned again */
    static uint64_t sc_ln[SC_COUNT];
    uint64_t t_start = cyc();
    static sim_t sim;
    static det_t det;
    for (int sc = 0; sc < SC_COUNT; sc++) {
        if (only >= 0 && sc != only) continue;
        const sim_info_t *in = sim_info(sc);
        for (int r = 0; r < n; r++) {
            sim_init(&sim, sc, (uint32_t)(r * 7919 + 17));
            det_init(&det, NULL);
            sim_out_t o;
            det_event_t ev, first_alert;
            int crash = 0, tip = 0, rej = 0;
            memset(&first_alert, 0, sizeof(first_alert));
            while (sim_next(&sim, &o)) {
                if (o.kind == 1) {
                    det_gps(&det, o.t, o.speed, o.fix);
                    continue;
                }
                uint64_t c0 = cyc();
                int v = det_step(&det, o.t, o.a, o.w, &ev);
                uint64_t dc = cyc() - c0;
                steps++;
                if (dc > worst) worst = dc;
                double us = (double)dc * 1e6 / cs;
                int b = (int)(us * 10.0);
                hist[b > HBINS ? HBINS : b]++;
                /* lean truth is the bike's; after the sensor turned in its mount (remount) the
                 * comparison only means something once the mount is learned again */
                int mount_moved = sc == SC_REMOUNT && sim.t >= sim.r_t0 && sim.r_t0 > 0.0 && det.n_realign == 0;
                if (det.lean_src == 0 && sim.mode == 0 && sim.v > 5.0f && det.state == DS_RIDING && !mount_moved) {
                    double e = det.lean_deg - sim.phi * 57.29578;
                    lean_se += e * e;
                    lean_n++;
                    sc_lse[sc] += e * e; sc_ln[sc]++; if (fabs(e) > sc_lmax[sc]) sc_lmax[sc] = fabs(e);
                    if (fabs(e) > lean_max) lean_max = fabs(e);
                }
                if (v == DV_CRASH && !crash && sim.mode == 1 && fabsf(sim.rho) > 0.9f) {
                    side_n++;
                    if (ev.side == 0) { side_unknown++; sc_side[sc][2]++; }
                    else if ((ev.side > 0) == (sim.rho > 0)) { side_ok++; sc_side[sc][0]++; }
                    else {
                        sc_side[sc][1]++;
                        if (verbose && sc_side[sc][1] <= 3) {
                            printf("  SIDE %-9s rho %.0f th %.0f | roll_g %.0f pitch_g %.0f tilt %.0f axes %d right_s %.1f r=(%.2f %.2f %.2f) M-y=(%.2f %.2f %.2f)\n",
                                   in->id, sim.rho * 57.3, sim.th * 57.3, det.roll_g, det.pitch_g, det.tilt_deg, det.axes_ok, det.right_s,
                                   det.right_acc[0], det.right_acc[1], det.right_acc[2], -sim.M[1], -sim.M[4], -sim.M[7]);
                        }
                    }
                }
                if (v == DV_CRASH) { if (!crash) first_alert = ev; crash++; }
                else if (v == DV_TIPOVER) tip++;
                else if (v == DV_REJECT) rej++;
            }
            res_t *x = &R[sc];
            if (det.n_realign) sc_realign[sc]++;
            x->runs++;
            x->rejects += rej;
            if (crash) {
                x->alerts++;
                double dl = first_alert.t_decide - first_alert.t_trigger;
                x->sum_decide += dl;
                if (dl > x->max_decide) x->max_decide = dl;
                x->kinds[first_alert.kind]++;
            }
            if (tip) x->notifies++;
            int pass;
            switch (in->expect) {
            case EX_ALERT: pass = crash > 0; break;
            case EX_NOTIFY: pass = tip > 0 && crash == 0; break;
            case EX_SILENT: pass = crash == 0 && tip == 0; break;
            default: pass = 1; break;
            }
            x->pass += pass;
            if (verbose && !pass) {
                printf("  FAIL %-10s seed %-6d fs %.0f range %.0fg: crash %d tip %d rej %d%s%s\n",
                       in->id, r * 7919 + 17, sim.fs, sim.range_g, crash, tip, rej,
                       crash ? " - " : "", crash ? first_alert.reason : "");
            }
        }
    }
    double secs = (double)(cyc() - t_start) / cs;

    int alert_runs = 0, alert_hit = 0, silent_runs = 0, silent_false = 0, notify_runs = 0, notify_ok = 0;
    printf("\nRiderSOS Crash Lab - %d randomised runs per scenario\n\n", n);
    printf("  %-10s %-46s %-7s %6s %6s %8s\n", "scenario", "description", "expect", "pass", "alert", "decide");
    for (int sc = 0; sc < SC_COUNT; sc++) {
        res_t *x = &R[sc];
        if (!x->runs) continue;
        const sim_info_t *in = sim_info(sc);
        const char *ex = in->expect == EX_ALERT ? "ALERT" : in->expect == EX_NOTIFY ? "notify"
                       : in->expect == EX_SILENT ? "silent" : "(info)";
        char dec[16] = "-";
        if (x->alerts) snprintf(dec, sizeof(dec), "%.2f s", x->sum_decide / x->alerts);
        printf("  %-10s %-46s %-7s %5.1f%% %5.1f%% %8s\n", in->id, in->title, ex,
               100.0 * x->pass / x->runs, 100.0 * x->alerts / x->runs, dec);
        if (in->expect == EX_ALERT) { alert_runs += x->runs; alert_hit += x->alerts; }
        if (in->expect == EX_SILENT) { silent_runs += x->runs; silent_false += x->alerts; }
        if (in->expect == EX_NOTIFY) { notify_runs += x->runs; notify_ok += x->pass; }
    }
    double p50 = pct(0.50, steps), p999 = pct(0.999, steps);
    double wmax = (double)worst * 1e6 / cs;
    printf("\n  crashes detected      %d / %d  (%.2f%%)\n", alert_hit, alert_runs,
           alert_runs ? 100.0 * alert_hit / alert_runs : 0.0);
    printf("  false alarms          %d / %d  (%.2f%%) in non-crash rides\n", silent_false, silent_runs,
           silent_runs ? 100.0 * silent_false / silent_runs : 0.0);
    printf("  tip-overs classified  %d / %d\n", notify_ok, notify_runs);
    printf("  detector compute      p50 %.1f us   p99.9 %.1f us   worst %.1f us per sample  (%llu samples)\n",
           p50, p999, wmax, (unsigned long long)steps);
    if (verbose) {
        for (int sc = 0; sc < SC_COUNT; sc++) {
            printf("  %-10s lean rms %5.1f max %5.1f | side ok %d wrong %d unknown %d | mount re-learned in %d runs\n",
                   sim_info(sc)->id, sc_ln[sc] ? sqrt(sc_lse[sc] / sc_ln[sc]) : 0.0, sc_lmax[sc],
                   sc_side[sc][0], sc_side[sc][1], sc_side[sc][2], sc_realign[sc]);
        }
    }
    double lean_rms = lean_n ? sqrt(lean_se / (double)lean_n) : 0.0;
    printf("  lean estimate         %.1f deg RMS, %.1f deg worst vs model truth while riding (%llu samples)\n", lean_rms, lean_max, (unsigned long long)lean_n);
    printf("  fall side             %d / %d correct, %d unknown (mount axes not learned yet)\n", side_ok, side_n, side_unknown);
    printf("  wall time             %.1f s\n\n", secs);

    if (jpath) {
        FILE *f = fopen(jpath, "w");
        if (!f) { perror(jpath); return 1; }
        fprintf(f, "{\"runs_per_scenario\":%d,\"samples\":%llu,\"p50_us\":%.2f,\"p999_us\":%.2f,\"worst_us\":%.2f,"
                   "\"wall_s\":%.2f,\"crash_hit\":%d,\"crash_runs\":%d,\"false_alarm\":%d,\"silent_runs\":%d,"
                   "\"notify_ok\":%d,\"notify_runs\":%d,\"lean_rms\":%.2f,\"lean_max\":%.2f,\"side_ok\":%d,\"side_n\":%d,\"side_unk\":%d,\"time\":%ld,\"scenarios\":[",
                n, (unsigned long long)steps, p50, p999, wmax, secs, alert_hit, alert_runs, silent_false,
                silent_runs, notify_ok, notify_runs, lean_rms, lean_max, side_ok, side_n, side_unknown, (long)time(NULL));
        int first = 1;
        for (int sc = 0; sc < SC_COUNT; sc++) {
            res_t *x = &R[sc];
            if (!x->runs) continue;
            const sim_info_t *in = sim_info(sc);
            fprintf(f, "%s{\"id\":\"%s\",\"title\":\"%s\",\"expect\":%d,\"runs\":%d,\"pass\":%d,\"alerts\":%d,"
                       "\"notifies\":%d,\"decide_avg\":%.3f,\"decide_max\":%.3f}",
                    first ? "" : ",", in->id, in->title, in->expect, x->runs, x->pass, x->alerts, x->notifies,
                    x->alerts ? x->sum_decide / x->alerts : 0.0, x->max_decide);
            first = 0;
        }
        fprintf(f, "]}\n");
        fclose(f);
    }
    return 0;
}
