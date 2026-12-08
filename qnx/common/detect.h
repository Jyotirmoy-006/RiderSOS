/*
 * detect.h - RiderSOS two-wheeler crash detector (pure C99, no OS calls).
 *
 * The same file runs inside crashd on QNX (1 kHz SCHED_FIFO loop) and inside the Crash Lab
 * test runner, so the numbers in the lab are the numbers of the shipped code.
 *
 * Input : accelerometer (specific force, m/s^2, any mounting orientation), gyroscope (rad/s),
 *         GNSS ground speed (m/s, ~1 Hz, may be missing).
 * Output: one verdict per incident - CRASH, TIPOVER (bike fell over while parked/pushed) or
 *         REJECT (pothole, bump, dropped device ...), with features and a severity score.
 *
 * Physics used (see docs/DETECTION.md):
 *  - In a coordinated turn the measured force stays along the bike's own vertical axis, so a
 *    bike leaning 45 deg in a corner still reads "upright". A bike lying on the road reads
 *    ~90 deg. That makes "tilt vs. the riding reference" a clean, cornering-proof signal.
 *  - A crash needs two things: a trigger (impact, free fall, fast roll or sustained tilt) and
 *    an outcome (bike down after motion settles). Potholes give the first without the second.
 *  - Speed before the trigger separates a crash from a parked bike tipping over.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef RIDERSOS_DETECT_H
#define RIDERSOS_DETECT_H
#include <stdint.h>

#define DET_G 9.80665f

enum det_verdict { DV_NONE = 0, DV_CRASH = 1, DV_TIPOVER = 2, DV_REJECT = 3 };
enum det_state   { DS_CALIB = 0, DS_RIDING = 1, DS_OBSERVE = 2, DS_DOWN = 3 };
enum det_trigger { DT_NONE = 0, DT_IMPACT = 1, DT_FREEFALL = 2, DT_ROLL = 3, DT_TILT = 4 };
enum det_kind    { DK_NONE = 0, DK_LOWSIDE = 1, DK_HIGHSIDE = 2, DK_COLLISION = 3,
                   DK_IMPACT_LOW_SPEED = 4, DK_TIPOVER = 5, DK_POTHOLE = 6, DK_DROP = 7,
                   DK_UNCLEAR = 8, DK_MOUNT = 9 };

typedef struct {
    float impact_g;          /* |a| trigger, g                                   (4.0)  */
    float freefall_g;        /* |a| below this counts as free fall, g            (0.35) */
    float freefall_s;        /* free fall needed to trigger, s                   (0.10) */
    float roll_rate;         /* |gyro| trigger while tilted, rad/s               (3.0)  */
    float down_tilt_deg;     /* "bike down" if tilt above this                   (55)   */
    float upright_tilt_deg;  /* "bike upright" if tilt below this                (30)   */
    float sustain_tilt_s;    /* slow fall: tilt above down_tilt for this long    (1.0)  */
    float observe_s;         /* minimum wait after the trigger, s                (2.0)  */
    float observe_max_s;     /* decide by this time even if still moving, s      (6.0)  */
    float settle_g;          /* motion "settled" if |a| std-dev below this, g    (0.12) */
    float moving_kmh;        /* "was riding" if speed before trigger above this  (5)    */
    float severe_peak_g;     /* impact alone proves a crash if bike is down      (5.0)  */
    float drop_freefall_s;   /* long free fall at standstill = dropped device    (0.22) */
    float recover_s;         /* bike back upright this long ends DOWN state      (3.0)  */
    float riding_kmh;        /* "still being ridden": steady GNSS speed above    (10)   */
    float offset_s;          /* steady tilt while riding this long = mount moved (8.0)  */
} det_cfg_t;

typedef struct {
    int verdict;             /* enum det_verdict */
    int kind;                /* enum det_kind */
    int trigger;             /* enum det_trigger */
    int severity;            /* 0..100 */
    int gps_ok;              /* speed before the trigger was known */
    float t_trigger;         /* s, sensor time of the trigger */
    float t_decide;          /* s, sensor time of the verdict */
    float peak_g;
    float speed_before_kmh;
    float speed_after_kmh;
    float tilt_deg;          /* at decision */
    float rot_deg;           /* integrated rotation during the incident */
    float freefall_s;        /* longest free-fall run during the incident */
    float max_gyro;          /* rad/s */
    float lean_before_deg;   /* estimated lean when the incident started (+ = left) */
    int side;                /* side the bike lies on: +1 left, -1 right, 0 unknown */
    char reason[96];
} det_event_t;

typedef struct {
    det_cfg_t cfg;
    int state;
    /* time */
    double t_last;
    int have_t;
    /* filters (device frame) */
    float g_fast[3];         /* LPF of specific force, tau 0.15 s: current "up" direction */
    float g_ref[3];          /* riding reference "up", slow LPF while riding normally      */
    double calib_t0;
    float calib_sum[3];
    int calib_n;
    int rearm;               /* recalibrate only once riding resumes (after a device drop) */
    float amag_mean, amag_var;   /* EMA of |a| (g), tau 0.4 s, for "motion settled" */
    /* speed history (GNSS), ring */
    double sp_t[32];
    float sp_v[32];          /* km/h */
    int sp_fix[32];
    unsigned sp_n;
    double gps_last_t;
    float gps_last_kmh;
    int gps_last_fix;
    /* trigger bookkeeping */
    double ff_start;
    int in_ff;
    double tilt_since;
    int tilting;
    double up_since;
    int upright_run;
    double offset_since;     /* steady tilt while riding (mount turned) since */
    int offset_on;
    /* current incident */
    det_event_t cur;
    double obs_t0;
    float ff_run;
    /* attitude (see attitude() in detect.c) */
    float lean_turn;         /* lean from turn physics, deg, + = left */
    float lean_hist[32];     /* lean_turn every 0.1 s, last 3.2 s */
    double lean_hist_t;
    unsigned lean_hist_n;
    float right_acc[3];      /* learned lateral (right) axis, device frame */
    float right_s;           /* seconds of turning used to learn it */
    int axes_ok;
    float roll_g, pitch_g;   /* gravity-based roll / pitch vs riding reference, deg */
    /* live outputs (for dashboards) */
    float lean_deg;          /* best lean / roll estimate, deg, + = left */
    float pitch_deg;
    int lean_src;            /* 0 turn physics, 1 gravity + learned axes, 2 tilt only */
    float amag_g;
    float tilt_deg;
    float gyro;
    float speed_kmh;
    float motion_g;          /* std-dev of |a|: rider/bike movement */
    /* counters */
    uint32_t n_samples, n_triggers, n_crash, n_tipover, n_reject;
    uint32_t n_realign;      /* mount re-learned because the sensor moved while riding */
} det_t;

void det_default_cfg(det_cfg_t *c);
void det_init(det_t *d, const det_cfg_t *cfg);
/* GNSS speed update. fix = 0 if the receiver has no fix (speed unknown). */
void det_gps(det_t *d, double t, float speed_mps, int fix);
/* One IMU sample. Returns a verdict (DV_*) when an incident is decided, else DV_NONE. */
int det_step(det_t *d, double t, const float a[3], const float w[3], det_event_t *out);

const char *det_verdict_name(int v);
const char *det_kind_name(int k);
const char *det_state_name(int s);
const char *det_trigger_name(int t);

#endif
