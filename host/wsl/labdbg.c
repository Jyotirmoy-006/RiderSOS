/* labdbg - print every verdict of one scenario that fails its expectation (host debugging aid).
 *   gcc -O2 -o /tmp/rl/labdbg host/wsl/labdbg.c qnx/common/detect.c qnx/common/sim.c -lm
 *   /tmp/rl/labdbg <scenario> <runs>
 * SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "../../qnx/common/detect.h"
#include "../../qnx/common/sim.h"
int main(int argc, char **argv)
{
    int sc = sim_find(argc > 1 ? argv[1] : "gpsglitch"), n = argc > 2 ? atoi(argv[2]) : 200;
    if (sc < 0) return 1;
    for (int r = 0; r < n; r++) {
        sim_t sim; det_t det; sim_out_t o; det_event_t ev;
        uint32_t seed = 1000u + (uint32_t)r * 7919u;
        sim_init(&sim, sc, seed);
        det_init(&det, NULL);
        int crash = 0, tip = 0;
        char log[2048]; int len = 0; log[0] = 0;
        while (sim_next(&sim, &o)) {
            if (o.kind == 1) {
                det_gps(&det, o.t, o.speed, o.fix);
                if (o.t > sim.t_event - 1 && len < 1800)
                    len += snprintf(log + len, sizeof(log) - len, "  gps t=%.2f %.1f km/h\n", o.t, o.speed * 3.6);
                continue;
            }
            int v = det_step(&det, o.t, o.a, o.w, &ev);
            if (v != DV_NONE && len < 1900)
                len += snprintf(log + len, sizeof(log) - len, "  %s %s trig %s t %.2f->%.2f: %s\n", det_verdict_name(v),
                                det_kind_name(ev.kind), det_trigger_name(ev.trigger), ev.t_trigger, ev.t_decide, ev.reason);
            if (v == DV_CRASH) crash++;
            if (v == DV_TIPOVER) tip++;
        }
        if (getenv("RIDEAWAY")) {
            /* replay sosd's ride-away rule: seconds from the crash verdict until the detector is
             * riding again and a fresh GNSS fix >= 10 km/h has held for 2 s (checked at 10 Hz) */
            sim_init(&sim, sc, seed);
            det_init(&det, NULL);
            double t_crash = -1, held = 0, next = 0, last_gps_t = -10;
            float kmh = 0;
            while (sim_next(&sim, &o)) {
                if (o.kind == 1) { det_gps(&det, o.t, o.speed, o.fix); last_gps_t = o.t; kmh = o.fix ? o.speed * 3.6f : 0; continue; }
                int v = det_step(&det, o.t, o.a, o.w, &ev);
                if (v == DV_CRASH && t_crash < 0) { t_crash = o.t; next = o.t; }
                if (t_crash >= 0 && o.t >= next) {
                    next += 0.1;
                    int ok = (det.state == DS_RIDING || det.state == DS_CALIB) && o.t - last_gps_t < 2.0 && kmh >= 10.0f;
                    held = ok ? held + 0.1 : 0;
                    if (held >= 2.0) { printf("rideaway %.1f\n", o.t - t_crash); break; }
                }
            }
            if (t_crash >= 0 && held < 2.0) printf("rideaway never\n");
            continue;
        }
        int ex = sim_info(sc)->expect;
        int pass = ex == EX_ALERT ? crash > 0 : ex == EX_NOTIFY ? (tip > 0 && !crash) : ex == EX_SILENT ? (!crash && !tip) : 1;
        if (!pass) printf("run %d seed %u FAIL\n%s", r, seed, log);
    }
    return 0;
}
