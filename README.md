# RiderSOS: a real-time crash-call unit for two-wheelers, on QNX OS 8.0

**Category:** Automotive & Mobility · **QNX version:** QNX SDP 8.0 (QNX OS 8.0) · **Target:** x86_64 QEMU image built with `mkqnximage` (Raspberry Pi 5 / aarch64le builds with `ARCH=aarch64le`) · **Toolchain:** `qcc` (GCC 12.2, `gcc_ntox86_64`)

Cars in the EU must call 112 by themselves after a serious crash (eCall). Phones from Apple can do the same, but only for passenger cars. Motorcycles and scooters get neither, although their riders make up about 30% of the world's 1.19 million road deaths each year. In India alone more than 80,000 two-wheeler riders died in 2024. India's road transport minister, citing an AIIMS-Delhi-led committee (2026), says about 30% of road-crash victims, roughly 50,000 lives a year, could be saved with immediate hospital care.

RiderSOS is the crash-call unit those bikes are missing. It detects a two-wheeler crash, gives the rider a short window to cancel, then sends the rider's location, crash type and medical notes to emergency contacts, and keeps a tamper-evident black box of the crash. It runs on QNX because the alert chain must keep its timing and keep working when everything else on the bike's computer is overloaded or crashing.

**Live demo (recorded session from the QNX unit, replayed in the browser): https://ridersos.vercel.app**

## Judges: three ways to check it, from 30 seconds up

| Time | What | What you need |
|---|---|---|
| **30 s** | Open https://ridersos.vercel.app. A real slide-out recorded from the QNX unit replays: the bike goes down, the unit counts down 10 s, then the message is queued. Click the **Real-time proof**, **Incidents & black box** and **Crash Lab** tabs for the measured numbers. | A browser. Nothing to install. |
| **3 min** | [Demo video (2 min)](https://youtu.be/UxKiLTWbPMo): the same unit running live, a phone connected, the alarm on the phone, and recovery after `kill -9`. | A browser. |
| **20-60 min** | Run the unit yourself: `bash host/wsl/quickstart.sh` (builds, boots the QNX 8.0 image, deploys, prints the address). Then open http://localhost:8090 and press **Slide-out crash**. | QNX SDP 8.0 with a licence, WSL2 or Ubuntu, QEMU with KVM. |

The Android app is **optional** for judging: the console shows the phone screen next to the ride, driven by the same unit. To try the app anyway, [download the APK](https://github.com/Jyotirmoy-006/RiderSOS/raw/main/apk/RiderSOS-debug.apk) (debug-signed, not yet tested on a physical phone).

The website is a **replay** of a session recorded from the QNX unit, because QNX cannot run on web hosting. The buttons there are disabled and a banner says so. The measured numbers come from the unit; see "Results" below for what is simulated and what is measured.

![Live console: the ride scene is drawn from what the unit measures](docs/img/live.png)

The Live tab is a 3D view (three.js) of the unit's telemetry on a city street built from the simulator's course: a rigged rider on a street motorcycle, apartment blocks, street lights and trees, under a daylight sky. The rider's phone is shown beside it.

* **Test rides:** the street is the simulator's actual course (webd writes it when a ride starts), so the bike rides real curves; the bike is placed on it by the unit's sensor clock, and its lean, fall side, impacts and alert state come from the unit's telemetry. After a crash the bike keeps the simulated slide, which leaves the curve on its tangent like a real slide.
* **Phone rides:** the street is built from the path integrated from GNSS speed and the unit's lean (yaw rate = g·tan(lean)/v).
* **The phone** shows the rider app: heading-up map of the same street, ride status, I'M OK and hold-for-SOS buttons, test rides, the full-screen crash countdown and the SMS notification when help is called.
* Sky (HDRI) and asphalt, grass and pavement textures are photo-scanned [Poly Haven](https://polyhaven.com) assets (CC0).

![Hard cornering, lean from turn physics](docs/img/riding.png)
## Why it is different

| | Phone crash detection (iPhone, Pixel) | OEM eCall on premium bikes | Helmet / clip-on sensors | **RiderSOS** |
|---|---|---|---|---|
| Built for two-wheeler crash physics | No, cars only ([Apple](https://support.apple.com/en-sa/HT213225)) | Yes | Partly | **Yes: slide-out, highside, collision, rear-end, low-speed fall, parked tip-over** |
| Works on any bike, retrofit | Needs a recent phone | Only bikes that ship with it | Yes | **Yes: a small unit bolted to the frame** |
| Keeps working when other software misbehaves | App can be killed by battery optimisation | Vendor-specific | Depends on phone app | **Measured: crash path isolated by QNX priorities, processes restarted in tens of ms** |
| Evidence after the crash | No | Vendor-specific | No | **Tamper-evident black box: 10 s before and after, SHA-256 hash chain (hashed and chained, not cryptographically signed)** |
| Rider can cancel, desk can follow up | Yes | Yes | Varies | **Yes, plus follow-up location messages every 60 s** |

The three claims behind the product, each shown in the demo:

1. **It knows a crash from a pothole.** The detector uses the physics of a leaning bike: in a corner the measured force stays on the bike's own axis, so a bike leaning 50° in a turn still reads "upright", and a bike on the ground reads about 90°. A crash needs a trigger (impact, free fall, fast roll or sustained tilt) and an outcome (bike down after motion settles), and GNSS speed separates a crash from a parked bike falling over. See [docs/DETECTION.md](docs/DETECTION.md).
2. **Its timing does not depend on what else is running.** The crash path (`imud` → `crashd` → `sosd`) runs at fixed QNX priorities, pinned to its own CPU (CPU 3). The same detector code running as an ordinary round-robin task next to a 100%-load infotainment stack is about 15x slower at p99 on the same machine.
3. **It survives its own failures.** `kill -9` any process in the chain and `watchd` restarts it. `crashd` checkpoints its detector state into shared memory after every tick and a restarted `crashd` continues from it, so a crash that was being observed when it died is still reported (5/5 in `host/wsl/killtest.py`). `sosd` keeps the countdown as an absolute deadline in shared memory, so a restart neither loses nor stretches it (help called 15.16 s into a 15 s window after a kill at 5 s).

## What runs where

```
 Android phone (prototype sensor head + modem)            QNX OS 8.0 (QEMU on the laptop)
 ┌───────────────────────────┐   TCP 7000→9000   ┌──────────────────────────────────────────────┐
 │ accelerometer  ≤400 Hz    │ ────────────────▶ │ imud   prio 50  sensor link, stamps arrival   │
 │ gyroscope, GPS 1 Hz       │                   │   │ shared-memory ring + pulse                │
 │ full-screen "I'M OK"      │ ◀──── U / D ───── │ crashd prio 60  detector, 1 kHz deadline, CPU3│
 │ sends the SMS (modem)     │                   │   │ mailbox + pulse at prio 60                │
 └───────────────────────────┘                   │ sosd   prio 55  countdown → dispatch,         │
                                                 │        /dev/sos, black box (prio 30)          │
 Laptop browser  ◀──── http 8090 ───────────────  │ webd   prio 20  console, scenarios, faults    │
                                                 │ infod  prio 12  infotainment load (noisy)     │
                                                 │ crashd -S prio 12  same detector, no RT prio  │
                                                 │ watchd prio 62  supervisor + stall monitor    │
                                                 └──────────────────────────────────────────────┘
```

In the product, the phone's jobs move into the unit: an SPI IMU, a GNSS receiver and an LTE modem on the same board. The software split stays the same. Details: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Where the QNX-specific work is (for reviewers)

| QNX feature | Where |
|---|---|
| `SCHED_FIFO` priorities per process, set at spawn with `posix_spawnattr_setschedparam` | [qnx/watchd/watchd.c](qnx/watchd/watchd.c) `spawn_child()` |
| CPU pinning with `ThreadCtl(_NTO_TCTL_RUNMASK)` | [qnx/common/rtutil.h](qnx/common/rtutil.h) `rt_pin()`, used by crashd and the stall monitor |
| 1 kHz timer delivering a pulse (`timer_create` + `SIGEV_PULSE_INIT`, `TIMER_PRECISE`) | [qnx/common/rtutil.h](qnx/common/rtutil.h) `rt_periodic_pulse()`, [qnx/crashd/crashd.c](qnx/crashd/crashd.c) |
| Pulses carrying priority between processes (`ConnectAttach`, `MsgSendPulse`, `MsgReceivePulse`) | imud → crashd "samples arrived", crashd → sosd "verdict" ([qnx/imud/imud.c](qnx/imud/imud.c) `wake_detectors()`, [qnx/crashd/crashd.c](qnx/crashd/crashd.c)) |
| Cycle-accurate timing with `ClockCycles()` and `SYSPAGE_ENTRY(qtime)` | every latency number on the console |
| Resource manager `/dev/sos` (`resmgr_attach`, `iofunc`, `dispatch`) | [qnx/sosd/sosd.c](qnx/sosd/sosd.c): `cat /dev/sos`, `echo cancel > /dev/sos` |
| `slog2` logging | crashd and sosd: `slog2info -b sosd` |
| POSIX shared memory as a crash-safe state store | [qnx/common/rs_shm.h](qnx/common/rs_shm.h) |
| `mkqnximage` QEMU image, `qcc` cross build | [host/wsl/rider.sh](host/wsl/rider.sh), [qnx/Makefile](qnx/Makefile) |

## Results (measured on the QNX target, in QEMU on a Windows laptop)

![Crash Lab](docs/img/lab.png)

* **Crash Lab**, 200 randomised runs per scenario through the exact detector object code, on the QNX target: 1600/1600 crashes detected, 0/1800 false alarms in non-crash rides (city ride, hard cornering, potholes, speed bumps, gravel, emergency stop, dropped phone, side stand, phone turned in its mount while riding), 400/400 parked tip-overs classified as "notify only" (including tip-overs with a false GNSS speed fix). Detector compute: 0.6 µs per sample at p99.9. The lean angle the unit estimates while riding is within 2.8° RMS of the model's true lean, and when the unit names the side a crashed bike lies on it is right 933 / 933 times (667 crashes are reported as side unknown, mostly too slow or without GNSS to learn the bike's axes). Every run randomises speed, lean, impact, mounting orientation, sample rate (100-400 Hz), 8 g / 16 g accelerometer clipping, noise and GNSS lag. **These are physics-model scenarios, not real crashes.** The honest limitation is listed in the lab itself: a phone falling off its mount mid-ride rings the countdown ~90% of the time (the rider cancels); the production unit is bolted to the frame.
* **Timing under load.** The figures below come from an earlier run with infotainment burning 100% of every core; the raw logs of that run were not saved. The screenshot [docs/img/proof.png](docs/img/proof.png) is a different, idle (0% load) run and shows no large gap between the two detectors, so it does not back these numbers. Re-measure with `bash host/wsl/timing.sh` and keep the output before relying on them. Measured then: sample → verdict p99 **192 µs**, worst 1.1 ms for the real-time crash path; **3.0 ms** p99 for the identical code as an ordinary task. Verdict → sosd hand-off: 13 µs typical, 92 µs worst.
* **Recovery:** crashd back in service 22 ms after `kill -9`, sosd 107 ms (countdown continued), a frozen infotainment stack detected and restarted in 3.3 s, crash path unaffected.
* **Honesty about the VM:** a priority-63 monitor pinned to the crash CPU counts the times the whole virtual machine was frozen by QEMU / WSL / Windows. Late ticks during those stalls are counted separately, not hidden, and not blamed on QNX. On a quiet host they are rare; with a game running on the laptop they are frequent.

## Build and run

Requirements: Windows 11 with WSL2 (Ubuntu 24.04) or native Ubuntu, [QNX SDP 8.0 via QNX Everywhere](https://blackberry.qnx.com/en/products/qnx-everywhere) installed in `~/qnx800` with a license, QEMU with KVM, Python 3. For the phone: Android 8+ and the APK from `android/`.

```bash
# inside WSL / Ubuntu, from the repository root
bash host/wsl/setup.sh            # once: qemu, ssh key, KVM check
bash host/wsl/rider.sh build      # qcc cross-build of every QNX binary  -> build/x86_64
bash host/wsl/rider.sh image      # QNX 8.0 x86_64 QEMU image via mkqnximage -> ~/ridersos-vm
bash host/wsl/rider.sh up         # boot it (KVM): ssh :2223, console :8090, sensor link :9000
bash host/wsl/rider.sh deploy     # copy binaries + console, start watchd (which starts the rest)
```

Open **http://localhost:8090** on the laptop. Press **Slide-out crash** in the Live tab: a scenario streams into the unit through the same TCP link the phone uses, and the countdown, message and black box follow.

Useful checks:

```bash
bash host/wsl/rider.sh lab 200    # Crash Lab on the target (also from the Crash Lab tab)
bash host/wsl/faults.sh           # 100% load, kill crashd, kill sosd mid-countdown, freeze infotainment
bash host/wsl/bbtest.sh           # two crashes, copy black boxes off the unit, verify the hash chain
bash host/wsl/rider.sh ssh cat /dev/sos
```

### Connect the phone

1. Build or install the app: `android/` builds with Gradle 8.13 (`gradlew assembleDebug`), or download the prebuilt debug APK: [apk/RiderSOS-debug.apk](https://github.com/Jyotirmoy-006/RiderSOS/raw/main/apk/RiderSOS-debug.apk) (debug-signed, built from the current source; not yet tested on a physical phone).
2. **USB (simplest):** `adb reverse tcp:7000 tcp:9000` and keep the unit address `127.0.0.1:7000` in the app.
   **Wi-Fi:** on Windows run `python host\bridge\bridge.py`; it prints the address to type into the app (`<laptop-ip>:7000`). Allow Python through the firewall on private networks.
3. In the app: name, blood group, notes and emergency numbers → **Save** → **Start ride**. Mount the phone firmly. The console header shows `phone … Hz`.

When the unit dispatches, the phone sends the SMS to the emergency numbers (it is the unit's modem in this prototype). Optional second path: set `TWILIO_SID`, `TWILIO_TOKEN`, `TWILIO_FROM` before starting the bridge.

### Replay a real ride

Turn on "Record rides" in the app; it writes `.rsl` files to `Android/data/dev.ridersos.app/files/rides`. Copy one to the unit and play it through the live pipeline:

```bash
scp -P 2223 ride-*.rsl root@127.0.0.1:/data/ridersos/
bash host/wsl/rider.sh ssh /data/ridersos/bin/ridesim -f /data/ridersos/ride-XXXX.rsl
```

## Repository map

```
qnx/            QNX 8.0 sources (C11) and Makefile
  common/       detector (detect.c), scenario model (sim.c), shared state, SHA-256, RT helpers
  imud/ crashd/ sosd/ watchd/ webd/ infod/ tools/ (ridesim, crashlab, hog)
web/            unit console (single HTML file served by webd)
android/        rider app (Kotlin, framework APIs only)
host/wsl/       build, image, deploy and test scripts
host/bridge/    phone relay + optional SMS gateway (Python, stdlib)
host/verify_blackbox.py   checks black-box hashes and the chain
docs/           product, architecture, detection, demo script
```

## Status and limits

This is a working prototype, not a certified safety product. Crash detection has been tested on modelled scenarios, not on real crashes; recorded rides from the app can be replayed to check for false alarms on real roads. Numbers come from a QEMU virtual machine on a laptop; real hardware removes the hypervisor stalls but needs its own measurement. The console has no login and listens on loopback only. See [docs/PRODUCT.md](docs/PRODUCT.md) for the path to a product.

## License

MIT, see [LICENSE](LICENSE). Third-party files in `web/`: three.js r170 (MIT, `web/THREE-LICENSE.txt`) the Barlow Condensed font (SIL Open Font License, `web/BARLOW-OFL.txt`) and Poly Haven CC0 sky and textures (`web/assets/CREDITS.txt`).

## Sources

* WHO, Global status report on road safety 2023 (1.19 million deaths in 2021); powered two- and three-wheelers ≈30% of deaths ([WHO / IRTAD 2026](https://www.nrso.ntua.gr/irtad2026/wp-content/uploads/2026/04/IRTAD_2026_37.pdf)).
* India 2024: more than 80,000 two-wheeler rider deaths (tallies differ: 81,740 to 84,599). India 2022: ~75,000, 44% of 168,491 ([The Hindu](https://www.thehindu.com/business/uninsured-two-wheelers-are-a-major-safety-concern/article69072121.ece)); 84,599 in 2024 ([Times of India](https://timesofindia.indiatimes.com/india/over-1-1-lakh-2-wheeler-riders-and-pedestrians-killed-on-roads-in-2024/articleshow/130917119.cms)).
* AIIMS-Delhi-led committee finding (about 30% of road-crash victims savable with immediate care, about 50,000 lives a year), as cited by the Road Transport Minister in 2026 ([report](https://newswav.com/article/delhi-timely-treatment-could-prevent-50k-road-deaths-says-nitin-gadkari-A2606_Y3Q8mf)). Older estimate: Law Commission of India, 201st Report (2006), at least 50%.
* EU eCall mandatory for M1/N1 (cars, vans) ([Regulation 2017/79](https://eur-lex.europa.eu/legal-content/EN/TXT/PDF/?uri=CELEX:32017R0079)); Apple Crash Detection designed for passenger cars ([Apple Support](https://support.apple.com/en-sa/HT213225)).
