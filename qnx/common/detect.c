/*
 * detect.c - RiderSOS crash detector. See detect.h for the model.
 * Pure C99 + libm. No allocation, no OS calls, bounded work per sample (O(1) except a
 * 32-entry speed scan when an incident starts), so it is safe inside a 1 kHz real-time loop.
 *
 * SPDX-License-Identifier: MIT
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "detect.h"

#define RAD2DEG 57.29578f

void det_default_cfg(det_cfg_t *c)
{
    c->impact_g = 4.0f;
    c->freefall_g = 0.35f;
    c->freefall_s = 0.10f;
    c->roll_rate = 3.0f;
    c->down_tilt_deg = 55.0f;
    c->upright_tilt_deg = 30.0f;
    c->sustain_tilt_s = 1.0f;
    c->observe_s = 2.0f;
    c->observe_max_s = 6.0f;
    c->settle_g = 0.12f;
    c->moving_kmh = 5.0f;
    c->severe_peak_g = 5.0f;
    c->drop_freefall_s = 0.22f;
    c->recover_s = 3.0f;
    c->riding_kmh = 10.0f;
    c->offset_s = 8.0f;
}

void det_init(det_t *d, const det_cfg_t *cfg)
{
    memset(d, 0, sizeof(*d));
    if (cfg) {
        d->cfg = *cfg;
    } else {
        det_default_cfg(&d->cfg);
    }
    d->state = DS_CALIB;
    d->gps_last_t = -1e9;
}

static float vnorm(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float angle_deg(const float a[3], const float b[3])
{
    float na = vnorm(a), nb = vnorm(b);
    if (na < 1e-3f || nb < 1e-3f) {
        return 0.0f;
    }
    float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (na * nb);
    if (c > 1.0f) c = 1.0f;
    if (c < -1.0f) c = -1.0f;
    return acosf(c) * RAD2DEG;
}

void det_gps(det_t *d, double t, float speed_mps, int fix)
{
    unsigned i = d->sp_n % 32u;
    float kmh = (fix && isfinite(speed_mps) && speed_mps >= 0.0f) ? speed_mps * 3.6f : 0.0f;
    d->sp_t[i] = t;
    d->sp_v[i] = kmh;
    d->sp_fix[i] = fix && isfinite(speed_mps);
    d->sp_n++;
    d->gps_last_t = t;
    d->gps_last_kmh = kmh;
    d->gps_last_fix = d->sp_fix[i];
    d->speed_kmh = kmh;
}

/* max speed with a fix in [t0, t1]; returns 0 and *ok = 0 if none */
static float speed_max(const det_t *d, double t0, double t1, int *ok)
{
    float m = 0.0f;
    *ok = 0;
    unsigned n = d->sp_n < 32u ? d->sp_n : 32u;
    for (unsigned k = 0; k < n; k++) {
        unsigned i = (d->sp_n - 1u - k) % 32u;
        if (!d->sp_fix[i] || d->sp_t[i] < t0 || d->sp_t[i] > t1) {
            continue;
        }
        *ok = 1;
        if (d->sp_v[i] > m) {
            m = d->sp_v[i];
        }
    }
    return m;
}

/* fixes in [t0, t1]: how many, and how many at or above kmh */
static void speed_count(const det_t *d, double t0, double t1, float kmh, int *n_fix, int *n_fast)
{
    *n_fix = *n_fast = 0;
    unsigned n = d->sp_n < 32u ? d->sp_n : 32u;
    for (unsigned k = 0; k < n; k++) {
        unsigned i = (d->sp_n - 1u - k) % 32u;
        if (!d->sp_fix[i] || d->sp_t[i] < t0 || d->sp_t[i] > t1) {
            continue;
        }
        (*n_fix)++;
        if (d->sp_v[i] >= kmh) {
            (*n_fast)++;
        }
    }
}

/*
 * Is the bike still being ridden? Every fix of the last `win` seconds (at least 2, the newest
 * fresh) is above riding_kmh and the speed is holding. A bike that is down can slide fast for a
 * few seconds, but it decelerates at 0.4-0.7 g (15-25 km/h every second); a ridden bike does not.
 */
static int steady_riding(const det_t *d, double t, double win)
{
    if (!d->gps_last_fix || t - d->gps_last_t > 1.6) {
        return 0;
    }
    int n = 0;
    float oldest = 0.0f, newest = 0.0f;
    double t_old = 1e18, t_new = -1e18;
    unsigned m = d->sp_n < 32u ? d->sp_n : 32u;
    for (unsigned k = 0; k < m; k++) {
        unsigned i = (d->sp_n - 1u - k) % 32u;
        if (d->sp_t[i] < t - win || d->sp_t[i] > t) {
            continue;
        }
        if (!d->sp_fix[i] || d->sp_v[i] < d->cfg.riding_kmh) {
            return 0;
        }
        n++;
        if (d->sp_t[i] < t_old) { t_old = d->sp_t[i]; oldest = d->sp_v[i]; }
        if (d->sp_t[i] > t_new) { t_new = d->sp_t[i]; newest = d->sp_v[i]; }
    }
    return n >= 2 && newest >= 0.7f * oldest;
}

/* the sensor moved relative to the bike: forget the mount and learn it again while riding */
static void relearn_mount(det_t *d, double t)
{
    d->state = DS_CALIB;
    d->rearm = 1;
    d->axes_ok = 0;
    d->right_s = 0.0f;
    memset(d->right_acc, 0, sizeof(d->right_acc));
    memset(d->calib_sum, 0, sizeof(d->calib_sum));
    d->calib_n = 0;
    d->calib_t0 = t;
    d->tilting = 0;
    d->upright_run = 0;
    d->offset_on = 0;
    d->n_realign++;
}

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/*
 * Attitude of the bike, from the unit's own sensors.
 *  - Leaning in a corner is invisible to the accelerometer (the force stays on the bike's own
 *    axis). In a steady turn the yaw rate about the vertical is g*tan(phi)/v; the gyroscope sees
 *    its component along the bike's axis, w_z = yaw*cos(phi), so sin(phi) = v * w_z / g.
 *  - The same turns reveal the bike's lateral axis: the gyro component perpendicular to the
 *    bike's axis is -yaw*sin(phi) along the bike's y axis. yaw and lean always share a sign in
 *    a coordinated turn, so this vector always points to the bike's RIGHT, whatever the mount.
 *  - With that axis, the measured gravity gives a signed roll and pitch when the bike is NOT in a
 *    coordinated turn (falling, sliding, lying, on the side stand).
 */
static void attitude(det_t *d, double t, const float w[3], float dt)
{
    float n = vnorm(d->g_ref);
    if (n < 1e-3f) {
        return;
    }
    float z[3] = { d->g_ref[0] / n, d->g_ref[1] / n, d->g_ref[2] / n };
    float wz = dot3(w, z);
    int fresh = d->gps_last_fix && (t - d->gps_last_t) < 3.0;
    float v = fresh ? d->gps_last_kmh / 3.6f : 0.0f;
    float lt = 0.0f;
    if (v > 3.0f) {
        float s = v * wz / DET_G;
        if (s > 0.9f) s = 0.9f;
        if (s < -0.9f) s = -0.9f;
        lt = asinf(s) * RAD2DEG;
    }
    float al = dt / (0.06f + dt);
    d->lean_turn += al * (lt - d->lean_turn);
    if (t - d->lean_hist_t >= 0.1) {
        d->lean_hist_t = t;
        d->lean_hist[d->lean_hist_n % 32u] = d->state == DS_RIDING ? d->lean_turn : 0.0f;
        d->lean_hist_n++;
    }
    /* integrate (not average) the perpendicular rate while turning: the roll-in and roll-out
     * rates cancel over a turn, the lateral component -yaw*sin(phi) keeps adding up */
    float wn = vnorm(w);
    if (d->state == DS_RIDING && v > 4.0f && fabsf(wz) > 0.08f && wn < 1.5f && d->tilt_deg < 20.0f &&
        d->amag_g > 0.7f && d->amag_g < 1.8f) {
        float keep = 1.0f - dt / 120.0f;
        for (int i = 0; i < 3; i++) {
            d->right_acc[i] = d->right_acc[i] * keep + (w[i] - wz * z[i]) * dt;
        }
        d->right_s += dt;
    }
    float r[3];
    float rz = dot3(d->right_acc, z);
    for (int i = 0; i < 3; i++) r[i] = d->right_acc[i] - rz * z[i];
    float rn = vnorm(r);
    d->axes_ok = d->right_s > 3.0f && rn > 0.25f;
    float un = vnorm(d->g_fast);
    if (d->axes_ok && un > 1e-3f) {
        for (int i = 0; i < 3; i++) r[i] /= rn;
        float u[3] = { d->g_fast[0] / un, d->g_fast[1] / un, d->g_fast[2] / un };
        float f[3] = { z[1] * r[2] - z[2] * r[1], z[2] * r[0] - z[0] * r[2], z[0] * r[1] - z[1] * r[0] };
        float uz = dot3(u, z);
        d->roll_g = atan2f(dot3(u, r), uz) * RAD2DEG;
        d->pitch_g = atan2f(-dot3(u, f), uz) * RAD2DEG;
    } else {
        d->roll_g = d->pitch_g = 0.0f;
    }
    if (d->state == DS_RIDING && d->tilt_deg < 25.0f && v > 3.0f) {
        d->lean_deg = d->lean_turn;            /* riding: turn physics */
        d->pitch_deg = 0.0f;
        d->lean_src = 0;
    } else if (d->axes_ok) {
        d->lean_deg = d->roll_g;               /* falling / lying / parked: gravity */
        d->pitch_deg = d->pitch_g;
        d->lean_src = 1;
    } else {
        float side = d->cur.lean_before_deg < -3.0f ? -1.0f : 1.0f;
        d->lean_deg = side * d->tilt_deg;      /* mount axes not learned yet: magnitude only */
        d->pitch_deg = 0.0f;
        d->lean_src = 2;
    }
}

static void start_incident(det_t *d, double t, int trig)
{
    d->state = DS_OBSERVE;
    d->obs_t0 = t;
    d->ff_run = d->in_ff ? (float)(t - d->ff_start) : 0.0f;
    memset(&d->cur, 0, sizeof(d->cur));
    d->cur.trigger = trig;
    d->cur.t_trigger = (float)t;
    d->cur.peak_g = d->amag_g;
    d->cur.max_gyro = d->gyro;
    d->cur.freefall_s = d->ff_run;
    /* the lean of the 0.5-3 s before the trigger: by the time a slow fall triggers, the bike is
     * already off its turn and the turn physics no longer apply */
    {
        float best = 0.0f;
        unsigned n = d->lean_hist_n < 32u ? d->lean_hist_n : 32u;
        for (unsigned k = 3; k < n && k < 30u; k++) {      /* most recent clear lean wins */
            float l = d->lean_hist[(d->lean_hist_n - 1u - k) % 32u];
            if (fabsf(l) > 8.0f) { best = l; break; }
        }
        d->cur.lean_before_deg = best;
    }
    /* speed at the trigger: GNSS reports ~1 s late, so the fixes from 2.5 s before to 1 s
     * after the trigger describe the last ~3 s of real motion before it */
    int ok = 0;
    d->cur.speed_before_kmh = speed_max(d, t - 2.5, t + 1.0, &ok);
    d->cur.gps_ok = ok;
    d->n_triggers++;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* returns verdict or DV_NONE to keep observing */
static int decide(det_t *d, double t, int final)
{
    const det_cfg_t *c = &d->cfg;
    det_event_t *e = &d->cur;
    float tilt = d->tilt_deg;
    {
        int ok = 0;
        float sb = speed_max(d, (double)e->t_trigger - 2.5, (double)e->t_trigger + 1.0, &ok);
        e->speed_before_kmh = sb;
        e->gps_ok = ok;
    }
    int down = tilt > c->down_tilt_deg;
    int upright = tilt < c->upright_tilt_deg;
    /* "moving" needs one fix above moving_kmh and a second fix that agrees with it (at least half
     * its speed, or the fast fix is the only one): a single GNSS fix with a false speed
     * (multipath next to buildings) must not turn a parked bike that falls over into a crash
     * call. Stationary GNSS noise reaches 3-4 km/h, so the second fix must be consistent with
     * the first, not just above zero. */
    int n_fix = 0, n_fast = 0, n_move = 0;
    float agree = 0.5f * e->speed_before_kmh;
    if (agree < 0.6f * c->moving_kmh) agree = 0.6f * c->moving_kmh;
    speed_count(d, (double)e->t_trigger - 2.5, (double)e->t_trigger + 1.0, c->moving_kmh, &n_fix, &n_fast);
    speed_count(d, (double)e->t_trigger - 2.5, (double)e->t_trigger + 1.0, agree, &n_fix, &n_move);
    int moving = e->gps_ok && n_fast >= 1 && (n_move >= 2 || n_fix == 1);
    int stopped = e->gps_ok && !moving;
    int still_riding = d->gps_last_fix && (t - d->gps_last_t) < 3.0 && d->gps_last_kmh >= c->moving_kmh;
    int ridden = steady_riding(d, t, 3.0);
    e->speed_after_kmh = d->gps_last_fix ? d->gps_last_kmh : 0.0f;
    e->side = d->axes_ok ? (d->roll_g >= 0.0f ? 1 : -1)
            : (e->lean_before_deg > 3.0f ? 1 : e->lean_before_deg < -3.0f ? -1 : 0);
    e->tilt_deg = tilt;
    e->t_decide = (float)t;
    int v = DV_NONE;

    if (down && moving && ridden) {
        /* reads "lying on its side" but GNSS says the bike is still being ridden at a steady
         * speed: the sensor turned in its mount. Watch until the end of the window; if the bike
         * is still ridden then, it is not a crash. */
        if (final) {
            v = DV_REJECT;
            e->kind = DK_MOUNT;
            snprintf(e->reason, sizeof(e->reason), "sensor moved in its mount: %.0f deg, still riding at %.0f km/h",
                     tilt, d->gps_last_kmh);
        }
    } else if (down) {
        if (moving) {
            v = DV_CRASH;
            if (e->peak_g >= 8.0f && (e->rot_deg > 180.0f || e->freefall_s > 0.15f)) {
                e->kind = DK_HIGHSIDE;
                snprintf(e->reason, sizeof(e->reason), "thrown: %.1f g, %.0f deg rotation at %.0f km/h",
                         e->peak_g, e->rot_deg, e->speed_before_kmh);
            } else if (e->peak_g >= 8.0f) {
                e->kind = DK_COLLISION;
                snprintf(e->reason, sizeof(e->reason), "collision: %.1f g at %.0f km/h, bike down",
                         e->peak_g, e->speed_before_kmh);
            } else {
                e->kind = DK_LOWSIDE;
                snprintf(e->reason, sizeof(e->reason), "slide-out: bike down at %.0f deg after %.0f km/h",
                         tilt, e->speed_before_kmh);
            }
        } else if (stopped) {
            /* free fall BEFORE the impact = the device fell; a bike that is hit falls after */
            if (e->trigger == DT_FREEFALL && e->freefall_s >= c->drop_freefall_s) {
                v = DV_REJECT;
                e->kind = DK_DROP;
                snprintf(e->reason, sizeof(e->reason), "device dropped at standstill (%.2f s free fall)",
                         e->freefall_s);
            } else if (e->peak_g >= 8.0f) {
                v = DV_CRASH;
                e->kind = DK_IMPACT_LOW_SPEED;
                snprintf(e->reason, sizeof(e->reason), "hit while stopped: %.1f g, bike down", e->peak_g);
            } else {
                v = DV_TIPOVER;
                e->kind = DK_TIPOVER;
                snprintf(e->reason, sizeof(e->reason), "bike fell over at standstill (%.0f deg)", tilt);
            }
        } else {
            /* no GNSS: when in doubt, ask the rider (countdown) rather than stay silent */
            if (e->trigger == DT_FREEFALL && e->freefall_s >= c->drop_freefall_s &&
                e->rot_deg < 180.0f) {
                v = DV_REJECT;
                e->kind = DK_DROP;
                snprintf(e->reason, sizeof(e->reason), "free fall then rest, no GNSS: device drop");
            } else {
                v = DV_CRASH;
                e->kind = DK_UNCLEAR;
                snprintf(e->reason, sizeof(e->reason), "bike down, %.1f g, speed unknown (no GNSS)",
                         e->peak_g);
            }
        }
    } else if (upright) {
        if (final || d->motion_g < c->settle_g || still_riding) {
            v = DV_REJECT;
            e->kind = e->trigger == DT_IMPACT ? DK_POTHOLE : DK_UNCLEAR;
            snprintf(e->reason, sizeof(e->reason), "%s: %.1f g, bike stayed upright",
                     e->trigger == DT_IMPACT ? "road shock" : "transient", e->peak_g);
        }
    } else if (final) {
        /* partly tilted (e.g. resting against a kerb) */
        if (moving && !still_riding) {
            v = DV_CRASH;
            e->kind = DK_UNCLEAR;
            snprintf(e->reason, sizeof(e->reason), "stopped at %.0f deg tilt after %.0f km/h, %.1f g",
                     tilt, e->speed_before_kmh, e->peak_g);
        } else {
            v = DV_REJECT;
            e->kind = DK_UNCLEAR;
            snprintf(e->reason, sizeof(e->reason), "no crash outcome (tilt %.0f deg)", tilt);
        }
    }

    /* which side the bike lies on. Leaning into a turn decides it physically: a slide-out drops
     * the bike to the inside of the turn, a highside throws it to the outside. Without a clear
     * lean (collisions, rear-ends) the learned axes + gravity tell. */
    {
        float lb = e->lean_before_deg;
        int lean_side = lb > 10.0f ? 1 : lb < -10.0f ? -1 : 0;
        if (lean_side && e->kind == DK_HIGHSIDE) e->side = -lean_side;
        else if (lean_side && e->kind == DK_LOWSIDE) e->side = lean_side;
        else if (d->axes_ok) e->side = d->roll_g >= 0.0f ? 1 : -1;
        else e->side = 0;
    }
    if (v == DV_CRASH) {
        int s = 35;
        s += clampi((int)(e->peak_g * 2.5f), 0, 30);
        s += clampi((int)(e->speed_before_kmh / 2.5f), 0, 25);
        if (e->rot_deg > 180.0f) s += 10;
        e->severity = clampi(s, 1, 100);
        d->n_crash++;
    } else if (v == DV_TIPOVER) {
        e->severity = 10;
        d->n_tipover++;
    } else if (v == DV_REJECT) {
        e->severity = 0;
        d->n_reject++;
    }
    e->verdict = v;
    return v;
}

int det_step(det_t *d, double t, const float a[3], const float w[3], det_event_t *out)
{
    const det_cfg_t *c = &d->cfg;
    float dt = 0.005f;
    if (d->have_t) {
        double gap = t - d->t_last;
        if (gap > 0.0 && gap < 0.25) {
            dt = (float)gap;
        }
    }
    d->t_last = t;
    d->n_samples++;

    float amag = vnorm(a) / DET_G;
    float wmag = vnorm(w);
    d->amag_g = amag;
    d->gyro = wmag;

    if (!d->have_t) {
        d->have_t = 1;
        for (int i = 0; i < 3; i++) {
            d->g_fast[i] = a[i];
        }
        d->amag_mean = amag;
        d->calib_t0 = t;
    }
    float af = dt / (0.15f + dt);
    for (int i = 0; i < 3; i++) {
        d->g_fast[i] += af * (a[i] - d->g_fast[i]);
    }
    float am = dt / (0.4f + dt);
    float dev = amag - d->amag_mean;
    d->amag_mean += am * dev;
    d->amag_var += am * (dev * dev - d->amag_var);
    d->motion_g = sqrtf(d->amag_var > 0.0f ? d->amag_var : 0.0f);

    /* free-fall run */
    if (amag < c->freefall_g) {
        if (!d->in_ff) {
            d->in_ff = 1;
            d->ff_start = t;
        }
    } else {
        d->in_ff = 0;
    }
    float ff_now = d->in_ff ? (float)(t - d->ff_start) : 0.0f;

    if (d->state == DS_CALIB) {
        d->tilt_deg = 0.0f;
        d->lean_deg = d->pitch_deg = 0.0f;
        if (d->rearm) {
            /* after a device drop: only learn the mount again while clearly riding */
            int fresh = d->gps_last_fix && (t - d->gps_last_t) < 3.0;
            int riding = fresh ? d->gps_last_kmh >= c->moving_kmh
                               : (d->motion_g > 0.02f && d->motion_g < 0.5f);
            if (!riding) {
                d->calib_t0 = t;
                d->calib_n = 0;
                memset(d->calib_sum, 0, sizeof(d->calib_sum));
                return DV_NONE;
            }
        }
        for (int i = 0; i < 3; i++) {
            d->calib_sum[i] += a[i];
        }
        d->calib_n++;
        double el = t - d->calib_t0;
        if ((el >= 1.5 && d->motion_g < 0.08f) || el >= 3.0) {
            for (int i = 0; i < 3; i++) {
                d->g_ref[i] = d->calib_sum[i] / (float)d->calib_n;
            }
            if (vnorm(d->g_ref) < 0.5f * DET_G) {        /* calibrated during chaos: retry */
                memset(d->calib_sum, 0, sizeof(d->calib_sum));
                d->calib_n = 0;
                d->calib_t0 = t;
            } else {
                d->state = DS_RIDING;
                d->rearm = 0;
            }
        }
        return DV_NONE;
    }

    d->tilt_deg = angle_deg(d->g_fast, d->g_ref);
    attitude(d, t, w, dt);

    if (d->state == DS_RIDING) {
        /* slowly follow the mount (phone re-seated, luggage) while clearly riding upright */
        if (d->tilt_deg < 25.0f && amag > 0.6f && amag < 1.6f) {
            float ar = dt / (30.0f + dt);
            for (int i = 0; i < 3; i++) {
                d->g_ref[i] += ar * (d->g_fast[i] - d->g_ref[i]);
            }
        }
        if (d->tilt_deg > c->down_tilt_deg) {
            if (!d->tilting) {
                d->tilting = 1;
                d->tilt_since = t;
            }
        } else {
            d->tilting = 0;
        }
        /* In a coordinated turn the tilt reads ~0 whatever the lean, so a tilt that stays put
         * between 20 deg and "down" while the bike is ridden at a steady speed is not the bike:
         * the sensor sits at a new angle in its mount. Learn the mount again. */
        if (d->tilt_deg > 20.0f && d->tilt_deg <= c->down_tilt_deg && d->motion_g < 0.3f &&
            steady_riding(d, t, 3.0)) {
            if (!d->offset_on) {
                d->offset_on = 1;
                d->offset_since = t;
            } else if (t - d->offset_since >= c->offset_s) {
                relearn_mount(d, t);
                return DV_NONE;
            }
        } else {
            d->offset_on = 0;
        }
        int trig = DT_NONE;
        if (amag >= c->impact_g) {
            trig = DT_IMPACT;
        } else if (ff_now >= c->freefall_s) {
            trig = DT_FREEFALL;
        } else if (wmag >= c->roll_rate && d->tilt_deg > 40.0f) {
            trig = DT_ROLL;
        } else if (d->tilting && (t - d->tilt_since) >= c->sustain_tilt_s) {
            trig = DT_TILT;
        }
        if (trig != DT_NONE) {
            start_incident(d, t, trig);
        }
        return DV_NONE;
    }

    if (d->state == DS_OBSERVE) {
        det_event_t *e = &d->cur;
        if (amag > e->peak_g) e->peak_g = amag;
        if (wmag > e->max_gyro) e->max_gyro = wmag;
        e->rot_deg += wmag * dt * RAD2DEG;
        if (ff_now > e->freefall_s) e->freefall_s = ff_now;
        double el = t - d->obs_t0;
        int v = DV_NONE;
        if (el >= c->observe_max_s) {
            v = decide(d, t, 1);
        } else if (el >= c->observe_s && (d->motion_g < c->settle_g || d->tilt_deg < c->upright_tilt_deg)) {
            v = decide(d, t, 0);
        }
        if (v != DV_NONE) {
            if (out) {
                *out = *e;
            }
            if (v == DV_REJECT && (e->kind == DK_DROP || e->kind == DK_MOUNT)) {
                /* the sensor itself moved: learn the mounting again once riding resumes */
                relearn_mount(d, t);
                return v;
            }
            d->state = (v == DV_REJECT) ? DS_RIDING : DS_DOWN;
            d->tilting = 0;
            d->upright_run = 0;
        }
        return v;
    }

    /* DS_DOWN: wait until the bike is back upright for a while, then re-arm */
    if (d->tilt_deg >= c->upright_tilt_deg && steady_riding(d, t, 4.0)) {
        /* still reads "down", but it has been ridden at a steady speed for 4 s: the sensor was
         * moved (e.g. phone turned in its mount at a red light). Learn the mount again instead
         * of staying blind in DOWN. */
        relearn_mount(d, t);
        return DV_NONE;
    }
    if (d->tilt_deg < c->upright_tilt_deg) {
        if (!d->upright_run) {
            d->upright_run = 1;
            d->up_since = t;
        } else if (t - d->up_since >= c->recover_s) {
            d->state = DS_RIDING;
            d->upright_run = 0;
        }
    } else {
        d->upright_run = 0;
    }
    return DV_NONE;
}

const char *det_verdict_name(int v)
{
    static const char *n[] = { "none", "CRASH", "TIPOVER", "REJECT" };
    return (v >= 0 && v <= 3) ? n[v] : "?";
}

const char *det_kind_name(int k)
{
    static const char *n[] = { "-", "slide-out (lowside)", "thrown (highside)", "collision",
                               "hit while stopped", "parked tip-over", "road shock", "device drop",
                               "unclear", "sensor moved" };
    return (k >= 0 && k <= 9) ? n[k] : "?";
}

const char *det_state_name(int s)
{
    static const char *n[] = { "calibrating", "riding", "observing", "down" };
    return (s >= 0 && s <= 3) ? n[s] : "?";
}

const char *det_trigger_name(int t)
{
    static const char *n[] = { "-", "impact", "free fall", "fast roll", "sustained tilt" };
    return (t >= 0 && t <= 4) ? n[t] : "?";
}
