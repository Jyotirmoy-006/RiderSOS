/*
 * sim.c - RiderSOS scenario generator. Physics at 1 kHz, outputs at the sensor rate.
 *
 * Bike frame: x forward, y left, z up (along the bike's own vertical axis).
 * Riding is modelled as a coordinated turn: measured force stays on the bike's z axis with
 * magnitude g / cos(lean). Falls, slides and rest use an explicit attitude (roll rho, pitch th)
 * with a normal-force factor (0 = free fall). A loose device (dropped phone) is modelled
 * directly in the device frame.
 *
 * SPDX-License-Identifier: MIT
 */
#include <math.h>
#include <string.h>
#include "sim.h"

#define G 9.80665f
#define DEG2RAD 0.017453293f
#define DT 0.001f

static const sim_info_t INFO[SC_COUNT] = {
    { "ride",       "City ride: turns, braking, traffic light",        EX_SILENT },
    { "corners",    "Sport riding: 40-55 deg lean, fast flicks",       EX_SILENT },
    { "pothole",    "Pothole hit at speed (3-7 g)",                    EX_SILENT },
    { "bump",       "Speed bump taken fast",                           EX_SILENT },
    { "rough",      "Gravel / broken road for 20 s",                   EX_SILENT },
    { "hardbrake",  "Emergency stop (0.8-1.1 g)",                      EX_SILENT },
    { "drop",       "Phone dropped while standing",                    EX_SILENT },
    { "stand",      "Parked on the side stand",                        EX_SILENT },
    { "tipover",    "Parked bike falls over",                          EX_NOTIFY },
    { "lowside",    "Slide-out in a corner (lowside)",                 EX_ALERT },
    { "highside",   "Rider thrown (highside)",                         EX_ALERT },
    { "collision",  "Frontal collision with a car",                    EX_ALERT },
    { "rearend",    "Hit from behind at a red light",                  EX_ALERT },
    { "nogps",      "Slide-out in a tunnel (no GNSS)",                 EX_ALERT },
    { "getup",      "Slide-out, rider lifts the bike after 15 s",      EX_ALERT },
    { "slowfall",   "Low-speed fall in a U-turn (6-14 km/h)",          EX_ALERT },
    { "offmount",   "Phone falls off its mount while riding",          EX_MOUNT },
    { "remount",    "Rider turns the phone in its mount while riding", EX_SILENT },
    { "gpsglitch",  "Parked bike falls over, GNSS speed glitch",       EX_NOTIFY },
    { "pickup",     "Low-speed drop, rider lifts the bike and rides off", EX_ALERT },
};

const sim_info_t *sim_info(int scn)
{
    return (scn >= 0 && scn < SC_COUNT) ? &INFO[scn] : NULL;
}

int sim_find(const char *id)
{
    for (int i = 0; i < SC_COUNT; i++) {
        if (strcmp(INFO[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

/* ----------------------------------------------------------------- random */
static uint32_t rnd32(sim_t *s)
{
    uint64_t x = s->rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    s->rng = x;
    return (uint32_t)((x * 2685821657736338717ULL) >> 32);
}
static float urand(sim_t *s, float a, float b)
{
    return a + (b - a) * ((float)rnd32(s) / 4294967296.0f);
}
static float gauss(sim_t *s)
{
    float u1 = urand(s, 1e-7f, 1.0f), u2 = urand(s, 0.0f, 1.0f);
    return sqrtf(-2.0f * logf(u1)) * cosf(6.2831853f * u2);
}
static void rand_unit(sim_t *s, float v[3])
{
    float n;
    do {
        v[0] = gauss(s); v[1] = gauss(s); v[2] = gauss(s);
        n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    } while (n < 1e-3f);
    v[0] /= n; v[1] /= n; v[2] /= n;
}

static void rand_rot(sim_t *s, float M[9])
{
    /* uniform random rotation from a random unit quaternion */
    float q[4], n;
    do {
        for (int i = 0; i < 4; i++) q[i] = gauss(s);
        n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    } while (n < 1e-3f);
    float w = q[0] / n, x = q[1] / n, y = q[2] / n, z = q[3] / n;
    M[0] = 1 - 2 * (y * y + z * z); M[1] = 2 * (x * y - z * w);     M[2] = 2 * (x * z + y * w);
    M[3] = 2 * (x * y + z * w);     M[4] = 1 - 2 * (x * x + z * z); M[5] = 2 * (y * z - x * w);
    M[6] = 2 * (x * z - y * w);     M[7] = 2 * (y * z + x * w);     M[8] = 1 - 2 * (x * x + y * y);
}

static void mulv(const float M[9], const float v[3], float o[3])
{
    o[0] = M[0] * v[0] + M[1] * v[1] + M[2] * v[2];
    o[1] = M[3] * v[0] + M[4] * v[1] + M[5] * v[2];
    o[2] = M[6] * v[0] + M[7] * v[1] + M[8] * v[2];
}

static void add_imp(sim_t *s, float t0, float dur, float amp, float x, float y, float z)
{
    if (s->nimp >= 8) {
        return;
    }
    sim_imp_t *p = &s->imp[s->nimp++];
    p->t0 = t0; p->dur = dur; p->amp = amp;
    float n = sqrtf(x * x + y * y + z * z);
    p->dir[0] = x / n; p->dir[1] = y / n; p->dir[2] = z / n;
}

/* "up" direction (world z) expressed in the bike frame for roll rho (+ = leaning left) and
 * pitch th (+ = nose up). A bike leaning left sees world-up towards its right (-y). */
static void up_bike(float rho, float th, float u[3])
{
    u[0] = -sinf(th);
    u[1] = -sinf(rho) * cosf(th);
    u[2] = cosf(rho) * cosf(th);
}

/* ----------------------------------------------------------------- init */
enum { P_IDLE = 0, P_ACCEL, P_CRUISE, P_BRAKE, P_WAIT, P_EVENT, P_FALL, P_FLY, P_TUMBLE,
       P_SLIDE, P_REST, P_LIFT, P_RIDEAWAY, P_ROUGH, P_LOOSE_FF, P_LOOSE_REST, P_DONE };

void sim_init(sim_t *s, int scn, uint32_t seed)
{
    memset(s, 0, sizeof(*s));
    s->scn = scn;
    s->rng = 0x9E3779B97F4A7C15ULL ^ ((uint64_t)seed * 0xD1B54A32D192ED03ULL) ^ (uint64_t)scn << 40;
    if (s->rng == 0) s->rng = 1;
    for (int i = 0; i < 8; i++) (void)rnd32(s);
    s->fs = urand(s, 100.0f, 400.0f);
    s->range_g = urand(s, 0, 1) < 0.5f ? 8.0f : 16.0f;
    rand_rot(s, s->M);
    s->v_cruise = urand(s, 25.0f, 70.0f) / 3.6f;
    s->vib_g = urand(s, 0.03f, 0.10f);
    s->t_event = urand(s, 30.0f, 45.0f);   /* ride a while first: the unit learns the mount axes from turns */
    s->t_end = s->t_event + 14.0;
    s->phi_lean = urand(s, 15.0f, 35.0f) * DEG2RAD;
    s->p[0] = urand(s, 4.0f, 7.0f);          /* turn period */
    s->s_norm = 1.0f;
    s->gps_fix_allowed = 1;
    s->lat = 12.9716 + urand(s, -0.05f, 0.05f);   /* Bengaluru-ish start, purely cosmetic */
    s->lon = 77.5946 + urand(s, -0.05f, 0.05f);
    s->heading = urand(s, 0, 6.283f);
    s->next_imu = 0.0;
    s->next_gps = urand(s, 0.2f, 1.0f);
    s->next_turn = urand(s, 4.0f, 8.0f);
    switch (scn) {
    case SC_RIDE:   s->t_end = s->t_event + 26.0; break;
    case SC_CORNERS:
        s->phi_lean = urand(s, 40.0f, 55.0f) * DEG2RAD;
        s->p[0] = urand(s, 2.5f, 4.0f);
        s->v_cruise = urand(s, 45.0f, 90.0f) / 3.6f;
        s->t_end = 60.0;
        break;
    case SC_ROUGH: s->t_end = s->t_event + 22.0; break;
    case SC_LOWSIDE_NOGPS: s->gps_fix_allowed = 0; break;
    case SC_GETUP: s->t_end = s->t_event + 32.0; break;
    case SC_PICKUP:
        s->v_cruise = urand(s, 6.0f, 14.0f) / 3.6f;
        s->phi_lean = urand(s, 10.0f, 20.0f) * DEG2RAD;
        s->pick_s = urand(s, 2.0f, 5.0f);   /* original 2-4 s range, widened: failures are reported, not hidden */
        s->t_end = s->t_event + 30.0;
        break;
    case SC_REMOUNT:
        s->t_end = s->t_event + 24.0;
        break;
    case SC_GPSGLITCH:
        s->glitch_kmh = urand(s, 8.0f, 25.0f);
        s->t_end = s->t_event + 28.0;
        break;
    case SC_DROP: case SC_STAND: case SC_TIPOVER: case SC_REAREND: case SC_HARDBRAKE:
        s->t_end = s->t_event + 28.0;
        break;
    case SC_SLOWFALL:
        s->v_cruise = urand(s, 6.0f, 14.0f) / 3.6f;
        s->phi_lean = urand(s, 10.0f, 20.0f) * DEG2RAD;
        break;
    case SC_HIGHSIDE: s->v_cruise = urand(s, 40.0f, 90.0f) / 3.6f; break;
    case SC_COLLISION: s->v_cruise = urand(s, 30.0f, 80.0f) / 3.6f; break;
    default: break;
    }
}

/* ----------------------------------------------------------------- script */
static void enter(sim_t *s, int ph)
{
    s->phase = ph;
    s->phase_t = s->t;
}

static void start_fall(sim_t *s, float rate)
{
    s->mode = 1;
    s->rho = s->phi;
    s->th = 0.0f;
    s->rhod = rate;
    s->thd = 0.0f;
    s->s_norm = 0.6f;
    s->a_long = 0.0f;
    enter(s, P_FALL);
}

static void script(sim_t *s)
{
    float el = (float)(s->t - s->phase_t);
    float tt = (float)s->t;
    int scn = s->scn;
    switch (s->phase) {
    case P_IDLE:
        s->v = 0; s->a_long = 0; s->phi = 0;
        if (scn == SC_REAREND || scn == SC_STAND || scn == SC_TIPOVER || scn == SC_DROP) {
            /* these happen while stopped, but we still ride first so the speed history is real */
        }
        if (el > 2.0f) enter(s, P_ACCEL);
        break;
    case P_ACCEL:
        s->a_long = 2.5f;
        if (s->v >= s->v_cruise) { s->v = s->v_cruise; enter(s, P_CRUISE); }
        break;
    case P_CRUISE: {
        s->a_long = 0.3f * (s->v_cruise - s->v);
        float target;
        if (scn == SC_CORNERS) {
            /* twisty road: continuous left-right flicks */
            target = s->phi_lean * sinf(6.2831853f * tt / s->p[0]);
        } else {
            /* ordinary roads: mostly straight, with discrete turns (lean into the turn and out) */
            int force = tt >= s->t_event && !s->in_turn &&
                        (scn == SC_LOWSIDE || scn == SC_LOWSIDE_NOGPS || scn == SC_GETUP ||
                         scn == SC_SLOWFALL || scn == SC_HIGHSIDE || scn == SC_PICKUP);
            if (!s->in_turn && (tt >= s->next_turn || force)) {
                s->in_turn = 1;
                s->turn_t0 = tt;
                s->turn_dur = urand(s, 2.5f, 5.0f);
                s->turn_lean = (urand(s, 0, 1) < 0.5f ? -1.0f : 1.0f) * s->phi_lean * (force ? 1.0f : urand(s, 0.5f, 1.0f));
            }
            if (s->in_turn && tt - s->turn_t0 >= s->turn_dur) {
                s->in_turn = 0;
                s->next_turn = tt + urand(s, 2.0f, 7.0f);
            }
            target = s->in_turn ? s->turn_lean * sinf(3.14159265f * (tt - s->turn_t0) / s->turn_dur) : 0.0f;
        }
        float maxd = (scn == SC_CORNERS ? 1.6f : 0.8f) * DT;
        float d = target - s->phi;
        s->phi += d > maxd ? maxd : d < -maxd ? -maxd : d;
        if (tt < s->t_event) break;
        switch (scn) {
        case SC_RIDE:
            if (s->p[7] == 0.0f) { s->p[7] = 1.0f; enter(s, P_BRAKE); }
            break;
        case SC_CORNERS:
            break;
        case SC_POTHOLE:
            if (s->p[7] == 0.0f) {
                s->p[7] = 1.0f;
                add_imp(s, tt, urand(s, 0.02f, 0.04f), urand(s, 3.0f, 7.0f), 0.3f, 0.0f, 1.0f);
                s->thd = urand(s, 2.0f, 4.0f);     /* decays below */
            }
            break;
        case SC_BUMP:
            if (s->p[7] == 0.0f) {
                s->p[7] = 1.0f;
                float gap = 1.3f / (s->v > 3 ? s->v : 3);
                add_imp(s, tt, urand(s, 0.06f, 0.10f), urand(s, 1.5f, 3.5f), 0.2f, 0, 1);
                add_imp(s, tt + gap, urand(s, 0.06f, 0.10f), urand(s, 1.5f, 3.5f), 0.2f, 0, 1);
            }
            break;
        case SC_ROUGH:
            enter(s, P_ROUGH);
            s->vib_g = urand(s, 0.25f, 0.5f);
            s->p[1] = tt + urand(s, 0.5f, 1.5f);
            break;
        case SC_HARDBRAKE:
        case SC_DROP:
        case SC_STAND:
        case SC_TIPOVER:
        case SC_GPSGLITCH:
        case SC_REAREND:
            s->p[2] = scn == SC_HARDBRAKE ? -urand(s, 0.8f, 1.1f) * G : -urand(s, 0.35f, 0.6f) * G;
            enter(s, P_BRAKE);
            break;
        case SC_LOWSIDE:
        case SC_LOWSIDE_NOGPS:
        case SC_GETUP:
        case SC_SLOWFALL:
        case SC_PICKUP:
            /* wait until the bike is well into a corner */
            if (s->in_turn && fabsf(s->phi) > 0.8f * fabsf(s->turn_lean)) {
                start_fall(s, (s->phi > 0 ? 1.0f : -1.0f) * urand(s, 1.5f, 3.0f));
            }
            break;
        case SC_HIGHSIDE:
            if (s->in_turn && fabsf(s->phi) > 0.6f * fabsf(s->turn_lean)) {
                s->mode = 1;
                s->rho = s->phi;
                s->rhod = (s->phi > 0 ? -1.0f : 1.0f) * urand(s, 6.0f, 10.0f);
                s->thd = urand(s, -1.0f, 1.0f);
                s->s_norm = 1.0f;
                add_imp(s, tt, 0.12f, urand(s, 1.5f, 2.5f), 0, 0, 1);
                enter(s, P_FLY);
                s->p[3] = urand(s, 0.2f, 0.5f);       /* airborne time */
                s->p[4] = urand(s, 70.0f, 105.0f) * DEG2RAD * (s->phi > 0 ? -1.0f : 1.0f);
            }
            break;
        case SC_COLLISION:
            add_imp(s, tt, urand(s, 0.04f, 0.08f), urand(s, 10.0f, 25.0f), -1, urand(s, -0.3f, 0.3f), 0.1f);
            s->p[5] = s->v * urand(s, 0.1f, 0.3f);    /* speed left after the hit */
            enter(s, P_EVENT);
            break;
        case SC_REMOUNT:
            if (!s->r_on && s->p[7] == 0.0f) {
                /* one hand on the bars, the other turns the phone 30-120 deg in 0.6-2 s; the
                 * bike keeps going and the turns go on */
                s->p[7] = 1.0f;
                s->r_on = 1;
                memcpy(s->M0, s->M, sizeof(s->M0));
                rand_unit(s, s->rax);
                s->rang = urand(s, 30.0f, 120.0f) * DEG2RAD;
                s->rdur = urand(s, 0.6f, 2.0f);
                s->r_t0 = tt;
                add_imp(s, tt, 0.05f, urand(s, 0.8f, 2.0f), urand(s, -1, 1), urand(s, -1, 1), 1);
                add_imp(s, tt + s->rdur, 0.04f, urand(s, 0.8f, 2.0f), urand(s, -1, 1), urand(s, -1, 1), 1);
            }
            break;
        case SC_OFFMOUNT:
            s->mode = 2;
            mulv(s->M, (float[3]){ 0, 0, 1 }, s->dev_up);
            rand_unit(s, s->dev_w);
            for (int i = 0; i < 3; i++) s->dev_w[i] *= urand(s, 3.0f, 10.0f);
            s->s_norm = 0.0f;
            s->p[3] = urand(s, 0.30f, 0.45f);
            enter(s, P_LOOSE_FF);
            break;
        }
        break;
    }
    case P_BRAKE:
        s->a_long = scn == SC_RIDE ? -0.45f * G : s->p[2];
        s->phi *= 0.995f;
        if (s->v <= 0.0f) {
            s->v = 0; s->a_long = 0;
            enter(s, P_WAIT);
            /* rear-ends happen seconds after stopping; phones get dropped a bit later */
            s->p[6] = scn == SC_DROP ? urand(s, 5.0f, 10.0f) : urand(s, 2.5f, 4.0f);
        }
        break;
    case P_WAIT:
        s->v = 0; s->a_long = 0;
        if (scn == SC_RIDE && el > 4.0f) { enter(s, P_ACCEL); break; }
        if (scn == SC_HARDBRAKE) break;
        if (scn == SC_STAND || scn == SC_TIPOVER || scn == SC_GPSGLITCH) {
            /* roll onto the side stand */
            if (s->mode == 0) { s->mode = 1; s->rho = 0; s->th = 0; s->rhod = 0; s->s_norm = 1.0f; s->vib_g = 0.01f; }
            float target = 12.0f * DEG2RAD;
            if (s->rho < target) s->rho += 0.25f * DT;
            if ((scn == SC_TIPOVER || scn == SC_GPSGLITCH) && el > s->p[6] + 3.0f) {
                s->rhod = 0.05f;
                s->s_norm = 0.7f;
                s->t_fall = s->t;
                enter(s, P_FALL);
            }
            break;
        }
        if (el > s->p[6]) {
            if (scn == SC_DROP) {
                s->mode = 2;
                mulv(s->M, (float[3]){ 0, 0, 1 }, s->dev_up);
                rand_unit(s, s->dev_w);
                for (int i = 0; i < 3; i++) s->dev_w[i] *= urand(s, 3.0f, 10.0f);
                s->s_norm = 0.0f;
                float h = urand(s, 0.6f, 1.3f);
                s->p[3] = sqrtf(2.0f * h / G);
                enter(s, P_LOOSE_FF);
            } else if (scn == SC_REAREND) {
                add_imp(s, tt, urand(s, 0.05f, 0.10f), urand(s, 8.0f, 15.0f), 1, urand(s, -0.3f, 0.3f), 0.1f);
                s->p[5] = urand(s, 3.0f, 5.0f);
                enter(s, P_EVENT);
            }
        }
        break;
    case P_EVENT:
        /* collision / rear-end: impact under way, then the bike goes over */
        if (el > 0.08f) {
            s->v = s->p[5];
            s->phi = urand(s, -0.1f, 0.1f);
            start_fall(s, (urand(s, 0, 1) < 0.5f ? -1.0f : 1.0f) * urand(s, 1.0f, 2.5f));
        }
        break;
    case P_FALL: {
        /* inverted pendulum around the contact patch */
        float sgn = s->rho >= 0 ? 1.0f : -1.0f;
        s->rhod += sgn * (G / 0.6f) * sinf(fabsf(s->rho)) * DT * 0.5f;
        if (fabsf(s->rho) >= (s->p[1] ? s->p[1] : (s->p[1] = urand(s, 70.0f, 88.0f) * DEG2RAD))) {
            s->rho = sgn * s->p[1];
            s->rhod = 0;
            s->s_norm = 1.0f;
            float amp = scn == SC_TIPOVER ? urand(s, 2.0f, 4.0f) : urand(s, 2.5f, 5.0f);
            float u[3];
            up_bike(s->rho, s->th, u);
            add_imp(s, tt, urand(s, 0.03f, 0.06f), amp, u[0], u[1], u[2]);
            if (s->v > 0.5f) {
                s->fric_g = urand(s, 0.4f, 0.7f);
                s->scrape_g = urand(s, 0.3f, 0.8f);
                enter(s, P_SLIDE);
            } else {
                enter(s, P_REST);
            }
        }
        break;
    }
    case P_FLY:
        if (el > 0.15f && s->s_norm > 0.0f) s->s_norm = 0.0f;     /* rider/bike airborne */
        s->thd += urand(s, -20.0f, 20.0f) * DT;
        if (el > 0.15f + s->p[3]) {
            float u[3];
            up_bike(s->rho, s->th, u);
            add_imp(s, tt, urand(s, 0.02f, 0.05f), urand(s, 8.0f, 16.0f), u[0], u[1], u[2]);
            s->s_norm = 0.3f;
            enter(s, P_TUMBLE);
        }
        break;
    case P_TUMBLE:
        if (el > 0.3f) {
            float u[3];
            s->rho = s->p[4];
            s->th = urand(s, -0.3f, 0.3f);
            s->rhod = 0; s->thd = 0;
            up_bike(s->rho, s->th, u);
            add_imp(s, tt, 0.03f, urand(s, 4.0f, 10.0f), u[0], u[1], u[2]);
            s->s_norm = 1.0f;
            s->fric_g = 0.5f;
            s->scrape_g = urand(s, 0.4f, 0.8f);
            enter(s, P_SLIDE);
        }
        break;
    case P_SLIDE:
        if (s->v <= 0.0f) {
            s->v = 0; s->fric_g = 0; s->scrape_g = 0;
            enter(s, P_REST);
        }
        break;
    case P_REST:
        s->vib_g = 0.005f;
        if ((scn == SC_GETUP && el > 15.0f) || (scn == SC_PICKUP && el > s->pick_s)) {
            s->rhod = (s->rho > 0 ? -1.0f : 1.0f) * 0.8f;
            enter(s, P_LIFT);
        }
        break;
    case P_LIFT:
        if (fabsf(s->rho) < 0.03f) {
            s->mode = 0; s->phi = 0; s->rho = 0; s->rhod = 0; s->s_norm = 1.0f;
            s->vib_g = 0.05f;
            s->t_event = 1e9;           /* no new event */
            s->v_cruise = urand(s, 15.0f, 30.0f) / 3.6f;
            enter(s, P_RIDEAWAY);
        }
        break;
    case P_RIDEAWAY:
        if (el > 3.0f) {
            s->a_long = 2.0f;
            if (s->v > s->v_cruise) { s->v = s->v_cruise; s->a_long = 0; }
        }
        break;
    case P_ROUGH:
        s->a_long = 0.3f * (s->v_cruise * 0.6f - s->v);
        if (tt >= s->p[1]) {
            add_imp(s, tt, urand(s, 0.02f, 0.05f), urand(s, 2.0f, 5.0f), urand(s, -0.3f, 0.3f), urand(s, -0.3f, 0.3f), 1);
            s->p[1] = tt + urand(s, 0.8f, 2.0f);
            s->nimp = s->nimp >= 7 ? 0 : s->nimp;   /* recycle impulse slots */
        }
        if (el > 20.0f) { s->vib_g = 0.06f; enter(s, P_CRUISE); s->t_event = 1e9; }
        break;
    case P_LOOSE_FF:
        if (el > s->p[3]) {
            float imp_dir[3];
            rand_unit(s, imp_dir);
            float amp = scn == SC_DROP ? urand(s, 6.0f, 20.0f) : urand(s, 8.0f, 20.0f);
            add_imp(s, tt, urand(s, 0.005f, 0.015f), amp, imp_dir[0], imp_dir[1], imp_dir[2]);
            /* comes to rest flat (face up/down) or on its side */
            float r = urand(s, 0, 1);
            if (r < 0.4f) { s->dev_up[0] = 0; s->dev_up[1] = 0; s->dev_up[2] = 1; }
            else if (r < 0.7f) { s->dev_up[0] = 0; s->dev_up[1] = 0; s->dev_up[2] = -1; }
            else rand_unit(s, s->dev_up);
            s->dev_w[0] = s->dev_w[1] = s->dev_w[2] = 0;
            s->s_norm = 1.0f;
            if (scn == SC_OFFMOUNT) {
                s->fric_g = 0.8f;
                s->scrape_g = 0.5f;
            }
            enter(s, P_LOOSE_REST);
        }
        break;
    case P_LOOSE_REST:
        if (s->v <= 0.0f) { s->v = 0; s->fric_g = 0; s->scrape_g = 0; s->vib_g = 0.004f; }
        break;
    default:
        break;
    }
}

/* ----------------------------------------------------------------- physics + sensors */
static void physics(sim_t *s)
{
    s->phi_prev = s->phi;
    script(s);
    s->phid = (s->phi - s->phi_prev) / DT;
    if (s->mode == 0) {
        s->v += s->a_long * DT;
        if (s->v < 0) s->v = 0;
        s->thd *= 0.97f;          /* pothole pitch spike decays */
    } else {
        s->rho += s->rhod * DT;
        s->th += s->thd * DT;
        if (s->fric_g > 0 && s->v > 0) {
            s->v -= s->fric_g * G * DT;
            if (s->v < 0) s->v = 0;
        }
    }
    s->heading -= (s->mode == 0 && s->v > 1) ? G * tanf(s->phi) / s->v * DT : 0;
    s->lat += (double)s->v * cos(s->heading) * DT / 111320.0;
    s->lon += (double)s->v * sin(s->heading) * DT / (111320.0 * 0.974);
    s->t += DT;
    if (s->r_on) {
        /* mount turning: M = R(axis, angle(t)) * M0, smooth start and stop */
        float x = (float)((s->t - s->r_t0) / s->rdur);
        if (x >= 1.0f) { x = 1.0f; s->r_on = 0; }
        float f = x * x * (3.0f - 2.0f * x);
        s->rrate = s->r_on ? s->rang * 6.0f * x * (1.0f - x) / s->rdur : 0.0f;
        float a = s->rang * f, c = cosf(a), sn = sinf(a), k = 1.0f - c;
        float ux = s->rax[0], uy = s->rax[1], uz = s->rax[2];
        float R[9] = { c + ux * ux * k,      ux * uy * k - uz * sn, ux * uz * k + uy * sn,
                       uy * ux * k + uz * sn, c + uy * uy * k,      uy * uz * k - ux * sn,
                       uz * ux * k - uy * sn, uz * uy * k + ux * sn, c + uz * uz * k };
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                s->M[i * 3 + j] = R[i * 3] * s->M0[j] + R[i * 3 + 1] * s->M0[3 + j] + R[i * 3 + 2] * s->M0[6 + j];
    }
    /* speed history for GNSS lag, every 0.1 s */
    if (((unsigned)(s->t * 1000.0 + 0.5)) % 100u == 0u) {
        s->gps_hist[s->gh % 64u] = s->v;
        s->gh++;
    }
}

static void sense(sim_t *s, sim_out_t *o)
{
    float fb[3], wb[3];
    float t = (float)s->t;
    if (s->mode == 0) {
        float c = cosf(s->phi);
        fb[0] = s->a_long;
        fb[1] = 0.0f;
        fb[2] = G / (c > 0.2f ? c : 0.2f);
        float yaw = s->v > 1.0f ? G * tanf(s->phi) / s->v : 0.0f;
        /* body rates: lean rate about x, yaw rate split by the lean angle */
        wb[0] = -s->phid;                   /* leaning left = negative roll about x */
        wb[1] = -s->thd - yaw * sinf(s->phi);
        wb[2] = yaw * cosf(s->phi);
    } else if (s->mode == 1) {
        float u[3];
        up_bike(s->rho, s->th, u);
        for (int i = 0; i < 3; i++) fb[i] = G * s->s_norm * u[i];
        if (s->fric_g > 0 && s->v > 0) fb[0] -= s->fric_g * G;
        wb[0] = -s->rhod; wb[1] = -s->thd; wb[2] = 0.0f;
    } else {
        for (int i = 0; i < 3; i++) {
            fb[i] = G * s->s_norm * s->dev_up[i];
            wb[i] = s->dev_w[i];
        }
        if (s->fric_g > 0 && s->v > 0) fb[0] -= s->fric_g * G;
    }
    /* impulses */
    for (int k = 0; k < s->nimp; k++) {
        sim_imp_t *p = &s->imp[k];
        float x = (t - p->t0) / p->dur;
        if (x >= 0.0f && x <= 1.0f) {
            float m = p->amp * G * sinf(3.14159265f * x);
            for (int i = 0; i < 3; i++) fb[i] += m * p->dir[i];
            if (s->mode != 2) wb[0] += 0.3f * m / G * (p->dir[1] != 0 ? 1.0f : 0.2f);
        }
    }
    /* road vibration + scraping */
    float vib = (s->vib_g + s->scrape_g) * G;
    float eng = s->mode == 0 && s->v > 0.5f ? 0.04f * G * sinf(6.2831853f * 23.0f * t) : 0.0f;
    fb[0] += vib * 0.5f * gauss(s);
    fb[1] += vib * 0.5f * gauss(s);
    fb[2] += vib * gauss(s) + eng;
    for (int i = 0; i < 3; i++) wb[i] += 0.01f + 0.02f * gauss(s) + (s->scrape_g > 0 ? 0.4f * gauss(s) : 0);
    float fd[3], wd[3];
    if (s->mode == 2) {
        memcpy(fd, fb, sizeof(fd));
        memcpy(wd, wb, sizeof(wd));
    } else {
        mulv(s->M, fb, fd);
        mulv(s->M, wb, wd);
        if (s->rrate != 0.0f) {
            for (int i = 0; i < 3; i++) wd[i] += s->rax[i] * s->rrate;   /* device turning in its mount */
        }
    }
    float lim = s->range_g * G;
    for (int i = 0; i < 3; i++) {
        o->a[i] = fd[i] > lim ? lim : fd[i] < -lim ? -lim : fd[i];
        o->w[i] = wd[i] > 34.9f ? 34.9f : wd[i] < -34.9f ? -34.9f : wd[i];
    }
}

int sim_next(sim_t *s, sim_out_t *o)
{
    for (;;) {
        if (s->t >= s->t_end) {
            return 0;
        }
        if (s->t >= s->next_gps) {
            memset(o, 0, sizeof(*o));
            o->kind = 1;
            o->t = s->t;
            /* GNSS reports the speed of ~0.8 s ago */
            unsigned back = 8u;
            float v = s->gh > back ? s->gps_hist[(s->gh - 1u - back) % 64u] : s->v;
            v += 0.25f * gauss(s);
            if (s->scn == SC_GPSGLITCH && !s->glitch_done && s->t_fall > 0.0 && s->t >= s->t_fall - 0.3) {
                v = s->glitch_kmh / 3.6f;          /* multipath: one fix with a false speed */
                s->glitch_done = 1;
            }
            o->speed = v < 0 ? 0 : v;
            o->fix = s->gps_fix_allowed && s->t > 1.0;
            o->lat = s->lat;
            o->lon = s->lon;
            s->next_gps += 1.0 + 0.05 * gauss(s);
            return 1;
        }
        if (s->t >= s->next_imu) {
            memset(o, 0, sizeof(*o));
            o->kind = 0;
            o->t = s->t;
            sense(s, o);
            float j = 1.0f + 0.1f * gauss(s);
            if (j < 0.5f) j = 0.5f;
            s->next_imu += j / s->fs;
            return 1;
        }
        physics(s);
    }
}
