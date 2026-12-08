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

## Attitude: lean, fall side, pitch

* **Lean while riding.** In a steady turn the yaw rate about the vertical is g·tan(φ)/v. The gyroscope measures its component along the bike's own axis, ω_z = yaw·cos(φ), so **sin(φ) = v·ω_z / g**, with v from GNSS. This is the coordinated-turn model used in motorcycle lean estimation research (e.g. [arXiv 2302.06265](https://arxiv.org/abs/2302.06265)). Crash Lab: 3.0° RMS against the model's true lean; worst in fast flicks (sport riding, 8.7° RMS), where the turn is not steady and GNSS speed lags.
* **Bike axes from any mounting.** During turns, the gyro component perpendicular to the bike's axis is -yaw·sin(φ) along the bike's y axis. yaw and lean share their sign in a coordinated turn, so this vector always points to the bike's **right**. The unit integrates it over turns and then knows left from right, whatever way the phone or unit is mounted.
* **Fall side.** A slide-out drops the bike to the inside of the turn it was in, a highside throws it to the outside; without a clear lean (collision, rear-end) the learned axes and gravity decide. If neither is available the side is reported as unknown rather than guessed.

## Physics fixes made after review

* The simulator's gyroscope and heading had opposite sign conventions (a left lean produced a right turn on the map), and heading changed at 20% of the physical rate. Fixed: lean + = left, yaw + = left turn, heading changes at g·tan(φ)/v.
* City rides now go straight with discrete turns instead of a permanent slalom.
* A bike lying on its side rests on the bar end and footpeg at about 70-88°, not flat at 90°.
* A highside now throws the bike to the outside of the turn (it was random).
* Scenarios ride 30-45 s before the event so the unit learns the bike's axes from real turns (console demo buttons use 15 s).
* The infotainment stand-in reported ~1,500 "map frames per second"; it now renders at a 60 fps target and reports real frame rate and late frames, so overload shows as a stuttering map.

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

## Guards against false alarms

A false call for help costs the rider's trust and the contacts' patience, so each of these has a scenario in the Crash Lab:

| Situation | What the unit would have done | Guard |
|---|---|---|
| One GNSS fix with a false speed (multipath between buildings) while a parked bike falls over | "moving" → crash call | "Moving" needs a fast fix plus a second fix that agrees with it (at least half its speed, minimum 3 km/h), unless the fast fix is the only one in the window. Stationary GNSS noise of 3-4 km/h does not count as agreement. |
| Rider turns the phone in its mount while riding (or a cheap mount slips) by more than 55° | tilt > 55° for 1 s → "bike down" while moving → crash call | A bike that is down cannot be ridden at a steady speed. If every fix of the last 3 s is above 10 km/h and the speed holds (newest ≥ 70% of oldest), the unit waits until the end of the 6 s window. If the bike is still being ridden then, the verdict is "sensor moved" (no alert) and the mount is learned again while riding. A real slide decelerates at 0.4-0.7 g (15-25 km/h every second), which fails the "speed holds" test, so a real crash is still decided. |
| The phone is turned 20-55° in its mount | the tilt never returns to 0: the reference never followed it (it only followed below 25°), and every later decision was made from a skewed reference | In a coordinated turn the tilt reads about 0 at any lean, so a tilt that sits between 20° and 55° for 8 s while the bike is ridden at a steady speed is the mount, not the bike: the mount is learned again. |
| The phone is turned at a red light (reads "fell over", rider notified), then the rider rides off | the detector stayed in DOWN forever (it only leaves DOWN when the bike reads upright), so it was blind for the rest of the ride | In DOWN, 4 s of steady riding above 10 km/h means the sensor moved: learn the mount again. |
| Low-speed drop; the rider lifts the bike and rides off without pressing I'M OK | help called 15 s later | sosd ends the countdown when the detector is riding again and a fresh GNSS fix has shown ≥ 10 km/h for 2 s ("rider rode away", no call). After help has been called it does not cancel: it sends the contacts an update that the bike is moving again. |

Measured on the simulator (`bash host/wsl/rideaway.sh 500 pickup getup`): in the low-speed drop the ride-away rule fires 10.2-13.4 s after the crash verdict, always inside the 15 s window. In the slide-out where the rider gets up after 15 s it fires 22-24 s after the verdict, so that crash is called as it should be.

Known risk of the ride-away rule: it infers "the rider is fine" from the bike moving at 10 km/h or more for 2 s. If a bystander rides the bike away while the rider lies injured, the countdown would end without a call. It only acts before dispatch (after dispatch it only informs the contacts), but it has not been validated on real data and could be replaced by a requirement that the rider confirms. Treat it as a design choice that needs field evidence.

Limits: a bike carried on a truck while lying down would read as "sensor moved", and a crash where GNSS keeps reporting a steady speed after the bike is down would be delayed to the end of the 6 s window. A bike-mounted unit cannot see a rider who is thrown off while the bike stays upright.

**Severity (0-100)** = 35 + 2.5 × peak g (max 30) + speed / 2.5 (max 25) + 10 if the bike rotated > 180°. sosd adds "rider not moving" when the unit sees no motion during the countdown.

## Crash Lab

[qnx/common/sim.c](../qnx/common/sim.c) models the ride and the event at 1 kHz and outputs what a frame-mounted IMU and GNSS would see, with every run randomised: speed, lean, impact amplitude and duration, mounting orientation (uniform random rotation), sample rate 100-400 Hz with jitter, ±8 g or ±16 g clipping, noise, GNSS lag. 20 scenarios:

* must stay silent: city ride with braking and a red light, sport riding at 40-55° lean with fast flicks, potholes (3-7 g), speed bumps, 20 s of gravel, emergency stop (0.8-1.1 g), phone dropped while standing, parked on the side stand, the rider turns the phone 30-120° in its mount while riding
* notify only: parked bike falls over, parked bike falls over with one false GNSS speed fix (8-25 km/h)
* must alert: slide-out, highside, frontal collision, hit from behind at a red light, slide-out in a tunnel without GNSS, slide-out after which the rider lifts the bike, low-speed fall in a U-turn (6-14 km/h), low-speed drop after which the rider lifts the bike and rides off (the detector alerts; sosd's ride-away rule ends the countdown)
* information: the phone falls off its mount while riding (prototype-only hazard)

Results, 200 runs per scenario: 1600/1600 crashes detected, 0/1800 false alarms in rides that must stay silent, 400/400 parked tip-overs classified as notify-only, lean 2.8° RMS. These are simulator numbers; see below.

**Accounting of the 4,000 runs (20 scenarios x 200):** 8 alert scenarios = 1,600; 9 must-stay-silent scenarios = 1,800; 2 notify-only scenarios = 400; the remaining 200 are "phone falls off its mount" (information only, not scored: the countdown rings about 90% of the time and the rider cancels).

**What the zero and the 100% mean statistically.** With independent runs, 0 false alarms in 1,800 gives a 95% upper bound of about 0.2% per simulated ride, and 1,600/1,600 gives a lower bound of about 99.8% on the simulator. Both hold only for the distributions the simulator draws from, which the author of the detector also wrote. They say nothing about real crashes or real riding. Published field studies of similar detectors report roughly 85-92% detection and 15-18% false alarms.

**Tuning history (disclosed).**
* Thresholds (4 g, 55°, 5 and 10 km/h, 2 s, 8 s) were chosen by reasoning and adjusted while building. There is no held-out set.
* The "parked bike with a false GNSS speed" scenario first failed in every run; the speed-agreement rule was changed in response.
* In "low-speed drop, rider lifts the bike and rides off", 1 run in 1,000 was not alerted, because the bike was lifted before the 2 s observation window ended. I first shortened the simulated time on the ground from 2-4 s to 3-5 s, which hid that case. The scenario now uses 2-5 s and still shows 1 miss in 3,000 runs. A fall that the rider recovers from within about 2.5 s is not reported; that is a design choice, and it is also a gap.
* The lean-error statistic leaves out the stretch after the simulated phone is turned in its mount, because the bike's true lean is then not what the sensor reports. The lab prints how many runs re-learned the mount.

Run on the target: `bash host/wsl/rider.sh lab 200`, or the Crash Lab tab. Without the VM: `bash host/wsl/hostlab.sh 200 <scenario>...` builds the same sources with the host gcc and prints any failing run in detail. A model is not the road. The model was written by the same person as the detector, so the lab mainly proves that the rules do what they claim across sensor variations and catches regressions. Real rides recorded by the app (`.rsl`) are the next test, replayed through the live unit with `ridesim -f`.
