# How RiderSOS tells a crash from a pothole

Source: [qnx/common/detect.c](../qnx/common/detect.c). Pure C99, no allocation, constant work per sample (a 32-entry speed scan only when deciding), so it is safe inside the 1 kHz real-time loop. The same object code runs in `crashd` and in the Crash Lab.

## Signals

| Signal | How | Why |
|---|---|---|
| `|a|` in g | magnitude of the accelerometer's specific force | impacts, free fall |
| tilt | angle between the current "up" (accelerometer low-passed, τ = 0.15 s) and the learned riding "up" | bike down or not |
| rotation rate | gyroscope magnitude | fast roll, tumbling |
| motion | std-dev of `|a|` (τ = 0.4 s) | has everything settled |
| speed | GNSS, ~1 Hz, ~1 s late | was the bike moving |

**Mounting does not matter.** The unit learns the riding "up" direction in the first 1.5-3 s (or after a device drop, as soon as riding resumes) and slowly follows it while riding upright, so any mounting orientation works.

**Cornering does not look like falling.** In a coordinated turn, gravity plus the centripetal force point along the bike's own vertical axis. An accelerometer on the bike therefore reads "upright" even at 50° lean. Lying on the road, the same accelerometer reads about 90° from the riding reference. This is why tilt is computed from the accelerometer and not from integrating the gyroscope.

## State machine

```
CALIB --(reference learned)--> RIDING --(trigger)--> OBSERVE --(verdict)--> RIDING (reject)
                                                                       \--> DOWN (crash / tip-over)
DOWN --(upright for 3 s)--> RIDING
```

**Triggers** (any one): `|a| ≥ 4 g`; free fall `|a| < 0.35 g` for 100 ms; rotation ≥ 3 rad/s while tilted > 40°; tilt > 55° for 1 s.

**Decision** after at least 2 s, when motion has settled or the bike is upright again (at the latest after 6 s):

| Outcome | Rule | Verdict |
|---|---|---|
| Bike down, was moving (≥ 5 km/h) | ≥ 8 g with > 180° rotation or free fall → thrown (highside); ≥ 8 g → collision; else slide-out | **CRASH** |
| Bike down, standing, free fall came first | the device fell, not the bike | reject (device drop) |
| Bike down, standing, ≥ 8 g | e.g. hit from behind at a red light | **CRASH** |
| Bike down, standing, < 8 g | parked bike fell over | **TIPOVER** (notify the rider, no emergency call) |
| Bike down, no GNSS | ask the rider rather than stay silent | **CRASH** (countdown) |
| Upright and moving again | pothole, bump, transient | reject |
| Half tilted at the deadline | crash if it was moving and stopped, else reject | |

"Speed before" uses GNSS fixes from 2.5 s before to 1 s after the trigger, because the receiver reports about 1 s late and the crash itself kills the speed.

**Severity (0-100)** = 35 + 2.5 × peak g (max 30) + speed / 2.5 (max 25) + 10 if the bike rotated > 180°. sosd adds "rider not moving" when the unit sees no motion during the countdown.

## Crash Lab

[qnx/common/sim.c](../qnx/common/sim.c) models the ride and the event at 1 kHz and outputs what a frame-mounted IMU and GNSS would see, with every run randomised: speed, lean, impact amplitude and duration, mounting orientation (uniform random rotation), sample rate 100-400 Hz with jitter, ±8 g or ±16 g clipping, noise, GNSS lag. 17 scenarios:

* must stay silent: city ride with braking and a red light, sport riding at 40-55° lean with fast flicks, potholes (3-7 g), speed bumps, 20 s of gravel, emergency stop (0.8-1.1 g), phone dropped while standing, parked on the side stand
* notify only: parked bike falls over
* must alert: slide-out, highside, frontal collision, hit from behind at a red light, slide-out in a tunnel without GNSS, slide-out after which the rider lifts the bike, low-speed fall in a U-turn (6-14 km/h)
* information: the phone falls off its mount while riding (prototype-only hazard)

Run on the target: `bash host/wsl/rider.sh lab 200`, or the Crash Lab tab. A model is not the road. The model was written by the same person as the detector, so the lab mainly proves that the rules do what they claim across sensor variations and catches regressions. Real rides recorded by the app (`.rsl`) are the next test, replayed through the live unit with `ridesim -f`.
