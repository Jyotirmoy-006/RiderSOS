/*
 * sim.h - RiderSOS ride & crash scenario generator ("Crash Lab").
 *
 * Generates what a frame-mounted IMU and a GNSS receiver would report during a ride that
 * ends in a crash, a near-miss or an ordinary event (pothole, hard braking, parked tip-over,
 * dropped phone ...). Every run is randomised from a seed: speed, lean, impact strength and
 * duration, sensor mounting orientation (any), sample rate (100-400 Hz with jitter), sensor
 * noise, accelerometer range (8 g or 16 g clipping) and GNSS lag.
 *
 * Used by crashlab (thousands of runs, accuracy + timing) and ridesim (streams one run in
 * real time into the live unit, exactly like the phone does).
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef RIDERSOS_SIM_H
#define RIDERSOS_SIM_H
#include <stdint.h>

enum sim_expect { EX_SILENT = 0, EX_ALERT = 1, EX_NOTIFY = 2, EX_MOUNT = 3 };

enum sim_scn {
    SC_RIDE = 0, SC_CORNERS, SC_POTHOLE, SC_BUMP, SC_ROUGH, SC_HARDBRAKE, SC_DROP, SC_STAND,
    SC_TIPOVER, SC_LOWSIDE, SC_HIGHSIDE, SC_COLLISION, SC_REAREND, SC_LOWSIDE_NOGPS,
    SC_GETUP, SC_SLOWFALL, SC_OFFMOUNT, SC_REMOUNT, SC_GPSGLITCH, SC_PICKUP, SC_COUNT
};

typedef struct {
    const char *id;          /* short id, e.g. "lowside" */
    const char *title;       /* human title */
    int expect;              /* enum sim_expect */
} sim_info_t;

typedef struct {
    int kind;                /* 0 = IMU sample, 1 = GNSS fix */
    double t;                /* s since start */
    float a[3];              /* specific force, device frame, m/s^2 */
    float w[3];              /* angular rate, device frame, rad/s */
    float speed;             /* m/s (GNSS) */
    int fix;                 /* GNSS fix valid */
    double lat, lon;
} sim_out_t;

typedef struct {
    float t0, dur, amp;      /* s, s, g */
    float dir[3];            /* bike frame unit vector */
} sim_imp_t;

typedef struct {
    int scn;
    uint64_t rng;
    double t, t_end, t_event;
    double next_imu, next_gps;
    float fs;                /* nominal IMU rate */
    float range_g;           /* accelerometer clip */
    float M[9];              /* mount rotation bike->device */
    /* rider/bike state */
    int mode;                /* 0 ride (coordinated), 1 attitude (fall/slide/rest), 2 device loose */
    float v, v_cruise, a_long;
    float phi, phi_lean;     /* coordinated lean, rad */
    float phi_prev, phid;    /* lean rate, rad/s */
    float turn_t0, turn_dur, turn_lean, next_turn;   /* city riding: discrete turns */
    int in_turn;
    float rho, th, rhod, thd;/* attitude roll/pitch and rates */
    float s_norm;            /* normal-force factor (1 resting, 0 free fall) */
    float fric_g, scrape_g;
    float vib_g;
    float dev_up[3];         /* mode 2: "up" in device frame (loose device) */
    float dev_w[3];
    int phase;
    double phase_t;
    float p[8];              /* scenario parameters */
    sim_imp_t imp[8];
    int nimp;
    float gps_hist[64];      /* speed history, 0.1 s steps, for GNSS lag */
    unsigned gh;
    double lat, lon, heading;
    int gps_fix_allowed;
    /* SC_REMOUNT: the device turns in its mount while riding (rider re-seats the phone) */
    float M0[9], rax[3], rang, rdur, rrate;
    double r_t0;
    int r_on;
    /* SC_GPSGLITCH: one GNSS fix with a false speed (multipath) next to a parked tip-over */
    float glitch_kmh;
    int glitch_done;
    double t_fall;
    /* SC_PICKUP: seconds on the ground before the rider lifts the bike */
    float pick_s;
} sim_t;

const sim_info_t *sim_info(int scn);
int sim_find(const char *id);
void sim_init(sim_t *s, int scn, uint32_t seed);
/* next output event; returns 0 when the run is over */
int sim_next(sim_t *s, sim_out_t *o);

#endif
