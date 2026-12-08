# 3-minute demo video plan

Record the laptop screen (console at http://localhost:8090) and the phone (second camera or phone screen recording). Close games, Docker Desktop and other heavy apps first: they freeze the virtual machine and show up as host stalls. Use royalty-free or no music.

| Time | Show | Say (short) |
|---|---|---|
| 0:00-0:15 | Title card, then a scooter in traffic (own footage or none) | "About 350,000 riders of two- and three-wheelers die on the world's roads every year. When a car crashes, it can call for help itself. A motorcycle can't." |
| 0:15-0:30 | Apple / eCall facts on screen (text) | "eCall is mandatory for cars and vans in Europe. Phone crash detection is built for passenger cars. RiderSOS is the crash-call unit two-wheelers don't have, running on QNX OS 8.0." |
| 0:30-0:55 | Phone mounted on a bike / scooter (stand still), app "Start ride"; console shows `phone 400 Hz`, tilt ~0 | "The phone is the prototype's sensor head and modem. Every decision is made by the QNX unit." Lean the bike / tilt the phone 45° slowly, tilt stays near 0 in motion... keep it short. |
| 0:55-1:25 | Console: press **Slide-out crash**. Chart shows the impact and tilt to 90°, state turns red, countdown. Phone rings with the full-screen I'M OK screen | "The unit saw an impact, then the bike on the ground after 47 km/h. It gives the rider 15 seconds to cancel." Let it reach zero. |
| 1:25-1:45 | DISPATCHED. Phone sends the SMS; show the SMS arriving on a second phone with the maps link | "No answer, so the unit sends location, crash type, speed and blood group to the emergency contacts, and repeats the location every minute." |
| 1:45-2:00 | Press **Pothole** and **Phone dropped**: nothing happens. Crash Lab tab: 1400/1400, 0/1600 | "Potholes, speed bumps, hard braking, a dropped phone, a bike falling over in a parking lot: no false emergency call. Thousands of randomised rides through the shipped detector, on the QNX target." |
| 2:00-2:35 | Real-time proof tab: **100% load**, numbers stay ~200 µs vs 3 ms for the same code without priority. **kill -9 crashd**, **kill -9 sosd** during a countdown, it continues | "Infotainment at 100% on every core: the crash path keeps its timing; the same code as an ordinary task is 15 times slower. Kill the detector or the alert service: QNX restarts it in milliseconds, and the countdown carries on." |
| 2:35-2:50 | Incidents tab: black box chart, SHA-256; run `verify_blackbox.py` | "Every incident leaves a black box: ten seconds before and after, hashed and chained, for insurers and investigators." |
| 2:50-3:00 | Logo + one line | "RiderSOS. A crash call that keeps its promise, on any two-wheeler." |

Tips

* Before recording: `bash host/wsl/rider.sh deploy`, then **Reset timing stats** on the Real-time proof tab.
* Set the cancel window to 10 s to save time.
* For the SMS shot, put a second phone's number in the app's emergency contacts.
