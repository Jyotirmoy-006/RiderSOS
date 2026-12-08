# Architecture

## Processes

| Process | Priority | Job | If it dies |
|---|---|---|---|
| `watchd` | FIFO 62 (+ stall monitor thread at 63, pinned to CPU 3) | creates shared state, starts everything at its own priority, restarts dead or hung processes, measures "back in service" time | **single point of failure in the prototype.** `start.sh` starts it once and does not supervise it. The other processes keep running if it dies, but nothing restarts them any more. A product would start it from the QNX boot sequence with a restart policy (and a hardware watchdog); that is not built or tested here |
| `crashd` | FIFO 60, pinned to CPU 3 | detector; 1 kHz timer pulse + "samples arrived" pulse from imud; writes verdicts to the mailbox and pulses sosd at prio 60; checkpoints its whole detector state after every tick | restarted; continues from the checkpoint and processes the samples that arrived meanwhile, so an incident being observed is still decided |
| `sosd` | FIFO 55 (alert thread), 30 (black box), resource manager `/dev/sos` | countdown → dispatch → follow-ups, cancel / resolve / manual SOS, ride-away cancel, SHA-256 black box | restarted; state and deadlines are in shared memory, so a countdown continues and still ends on time; a verdict that arrived while it was down is read from the mailbox |
| `imud` | FIFO 50 | sensor link (TCP in the prototype, SPI in the product), stamps every sample with `ClockCycles()`, downlink to the phone (state, SMS requests) | restarted; phone reconnects |
| `webd` | FIFO 20 | console, SSE telemetry, demo controls (scenarios, load, fault injection) | restarted; browser reconnects |
| `infod` | RR 12, one thread per CPU | stand-in for navigation / music / connectivity; adjustable load; can crash or freeze on request | restarted |
| `crashd -S` | RR 12 | the same detector without real-time priority, for comparison only; never raises alerts | restarted |

## Data path and timing

1. imud parses a sample line, stamps `rx_cyc = ClockCycles()`, appends it to the shared ring and sends a pulse (priority 60) to crashd's channel.
2. crashd wakes, runs `det_step()` on each new sample, and records `ClockCycles() - rx_cyc` in a 1 µs histogram ("sample → verdict").
3. On a verdict crashd fills the shared mailbox (seqlock) and calls `MsgSendPulse()` at priority 60. sosd's alert thread receives it at that priority and records "verdict → sosd".
4. sosd stores the countdown as an absolute `CLOCK_MONOTONIC` deadline; its 10 Hz tick only checks it. Late ticks or a restarted sosd cannot make the rider wait longer than the cancel window. At the deadline it composes the message into the outbox; imud hands it to the phone ("D" line), the phone sends the SMS and reports back ("R" line), which reaches sosd as `echo delivered … > /dev/sos`.

Nothing in steps 1-3 blocks: no `MsgSend`, no locks shared across processes, no file I/O. File writing (black box) runs in a priority-30 thread.

## Shared state

`/ridersos` POSIX shared memory ([qnx/common/rs_shm.h](../qnx/common/rs_shm.h)). Each block has one writer; readers use a seqlock or monotonic counters, so a reader can never block a writer, and a killed writer can never leave a lock held. The ring holds ~40 s of samples at 400 Hz, which is what makes restarts and the black box possible.

## Restarting crashd in the middle of a crash

After every tick crashd copies its detector state (about 1 KB of plain data) and its position in the sample and GNSS rings into one of two checkpoint slots in shared memory, alternating, each under a seqlock. A crashd killed mid-write leaves the other slot intact. The new crashd takes the newer valid slot, checks it (same sensor source, ring position not yet overwritten, finite values) and continues: the samples that arrived while no crashd ran are processed at once (up to 512 per tick), and an incident that was being observed is decided normally. If three restarts in a row came back from a checkpoint without 5 s of healthy running in between, the saved state may be the problem, and crashd starts clean. A clean start replays the last 4 s of the ring to learn the mount and reports a crash decided during that replay.

Earlier versions always did the clean start and threw away verdicts found during the replay. A kill 2-4 s after the trigger then lost the crash, and a kill later in the incident re-learned "upright" from a bike lying on the road. `python3 host/wsl/killtest.py` kills crashd during the observe window of a slide-out: 5/5 crashes reported, 2.3-4.9 s after the kill. It also kills sosd 5 s into a 15 s countdown (help called after 15.16 s), and checks the ride-away cancel.

## Measuring honestly inside a VM

A QEMU guest on a laptop is sometimes frozen by the host. A thread at priority 63, pinned to the crash CPU, runs a 1 ms timer and counts oversleeps longer than 1.5 ms. Nothing inside QNX can delay the highest-priority thread on its own CPU, so those gaps are the hypervisor. crashd counts late ticks and delayed samples that overlap such a gap separately (`host misses`, `host delayed`), and the console shows them next to the QNX numbers instead of mixing them in.

## Security notes

* The console has no authentication and QEMU forwards its ports to `127.0.0.1` only; the Windows bridge is the only door to the LAN, and it only relays the sensor protocol.
* imud validates every line (finite numbers, ranges, contacts restricted to digits, `+`, `,`), webd only serves plain file names from two folders and accepts printable one-line commands.
* In the product, the console is replaced by an authenticated fleet backend, and QNX security policies (secpol) restrict which process may open `/dev/sos`.
