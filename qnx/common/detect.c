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
    int moving = e->gps_ok && e->speed_before_kmh >= c->moving_kmh;
    int stopped = e->gps_ok && !moving;
    int still_riding = d->gps_last_fix && (t - d->gps_last_t) < 3.0 && d->gps_last_kmh >= c->moving_kmh;
    e->speed_after_kmh = d->gps_last_fix ? d->gps_last_kmh : 0.0f;
    e->tilt_deg = tilt;
    e->t_decide = (float)t;
    int v = DV_NONE;

    if (down) {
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
            if (v == DV_REJECT && e->kind == DK_DROP) {
                /* the sensor itself moved: learn the mounting again once riding resumes */
                d->state = DS_CALIB;
                d->rearm = 1;
                memset(d->calib_sum, 0, sizeof(d->calib_sum));
                d->calib_n = 0;
                d->calib_t0 = t;
                return v;
            }
            d->state = (v == DV_REJECT) ? DS_RIDING : DS_DOWN;
            d->tilting = 0;
            d->upright_run = 0;
        }
        return v;
    }

    /* DS_DOWN: wait until the bike is back upright for a while, then re-arm */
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
                               "unclear" };
    return (k >= 0 && k <= 8) ? n[k] : "?";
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
