# RiderSOS as a product

## The problem, in one paragraph

A rider who crashes alone at night, on a highway shoulder or a rural road, depends on someone else noticing and calling for help. Cars are getting automatic emergency calls (EU eCall for cars and vans; phone crash detection designed for passenger cars). Some new connected scooters now send crash alerts (for example Ather and TVS models), but the large installed base of bikes without a telematics unit, and entry-level models, have nothing. That retrofit gap, plus fleets, is where RiderSOS aims. About 30% of the 1.19 million yearly road deaths are riders of powered two- and three-wheelers (WHO), and in India more than 80,000 two-wheeler riders died in 2024. India's road transport minister, citing an AIIMS-Delhi-led committee (2026), says about 30% of road-crash victims could be saved with immediate hospital care, roughly 50,000 lives a year. The time between the crash and the first call is the part nobody owns.

## Who buys it

| Customer | Why they pay | How it is sold |
|---|---|---|
| Two-wheeler makers (entry and mid-range models) | Safety feature for markets that are starting to regulate two-wheeler safety; differentiation without a premium price | Software on the bike's telematics unit or a small module; licence per bike |
| Delivery and ride-hailing fleets | Riders on the road all day, duty of care, insurance cost, faster incident response | Retrofit unit + fleet console subscription |
| Insurers | Verified crash time, place and severity; fewer disputed claims; faster first notice of loss | Data partnership; discounted premiums for equipped riders |
| Individual riders and families | Someone gets called if I cannot call | Retail retrofit unit + optional subscription for the cloud desk |

## Unique value proposition

**The crash call that keeps its promise on any two-wheeler: it detects two-wheeler crashes, calls for help within a fixed, measured time, and keeps working when the rest of the bike's software does not.**

Concretely, against what exists today:

* **Phone crash detection** is designed for passenger cars, needs a recent phone in the rider's pocket, and runs as an app that the phone can delay or stop. RiderSOS is bolted to the bike and decides on its own real-time OS.
* **OEM emergency call on premium motorcycles** proves the demand but ships only on expensive models and only from that maker. RiderSOS is a retrofit unit and a licensable software stack for any maker.
* **Helmet and clip-on crash sensors** depend on the rider's phone app to make the call and see the helmet, not the bike. RiderSOS judges the bike's motion together with GNSS speed, which is what separates a crash from a pothole, a dropped phone or a parked bike falling over.
* **None of them leave evidence.** RiderSOS writes a black box of the 10 s before and after every incident, hashed with SHA-256 and chained to the previous record, which an insurer or investigator can check with a 50-line script.

## Why QNX and not a phone or Linux board

* The alert chain has to win against everything else on the device: navigation, music, connectivity, updates. On QNX it runs at fixed priorities on its own CPU. In the demo, the identical detector code run as an ordinary task next to a busy infotainment stack is about 15x slower at p99, while the RiderSOS path stays near 200 µs.
* Parts of it will fail. A microkernel lets every part be a separate process that can be killed and restarted without taking the alert path down: in the demo, crashd is back in 22 ms and sosd continues a running countdown after `kill -9`.
* QNX is already inside vehicle telematics and digital cockpits, with safety-certified variants (QNX OS for Safety). A maker can run RiderSOS on the telematics unit it already ships instead of adding a box.

## Unit (target hardware, estimate)

| Part | Role |
|---|---|
| Arm SoC module (Cortex-A class) running QNX OS 8.0 | detector, alert state machine, black box |
| 6-axis IMU on SPI (±16 g accel, ±2000 °/s gyro), 400-1000 Hz | crash sensing |
| GNSS receiver | speed and location |
| LTE Cat-1 modem with eSIM, SMS + data | the call for help |
| Supercapacitor / small battery | keeps the unit alive for the call after the bike's battery is cut |
| Button + buzzer | cancel, manual SOS, local alarm |

Indicative bill of materials for a retrofit unit at volume is in the range of an entry smartphone's sensor + modem subset; exact cost needs supplier quotes. The software stack is unchanged between the prototype and this unit: `imud` reads SPI instead of TCP, and the SMS moves from the phone to the modem.

## Path from prototype to product

1. **Field data:** record real rides with the app on many bikes and roads (the `.rsl` replay path exists), tune thresholds on that data, and collect real crash data with test riders on a track (sliders, dummy).
2. **Hardware unit:** the board above, `imud` as an SPI driver, modem driver for SMS and data.
3. **Certification path:** QNX OS for Safety, ISO 26262 process for the alert path, UNECE / regional emergency-call rules where they apply to the market.
4. **Cloud desk:** the console's incident view becomes a fleet / emergency desk, with the bridge's Twilio path replaced by the unit's modem and a backend.

## Risks we know about

* Detection accuracy on real crashes is unproven; the lab is a physics model. Plan: field rides first, track tests second.
* False alarms cost trust. The cancel window, notify-only class for parked tip-overs and rejection of potholes / drops are designed for that, and the lab tracks it per scenario.
* Phone-as-sensor (the prototype) has a failure mode the product does not: the phone falling off its mount looks like a crash. The lab reports it openly.
