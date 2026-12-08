#!/usr/bin/env python3
"""
RiderSOS bridge (Windows / Linux host, Python 3.8+, standard library only).

1. Sensor relay: the phone on Wi-Fi connects to <laptop-ip>:7000; the bridge pipes the
   connection to the QNX unit's sensor link (127.0.0.1:9000, forwarded by QEMU through WSL).
   With USB instead of Wi-Fi you do not need this part:  adb reverse tcp:7000 tcp:9000
2. Optional SMS gateway: if TWILIO_SID / TWILIO_TOKEN / TWILIO_FROM are set, every new
   message in the unit's outbox (/api/outbox) is also sent through Twilio, as a second path
   in case the rider's phone cannot send (in the product: the unit's own LTE modem).

Usage:  python host/bridge/bridge.py [--listen 7000] [--unit 127.0.0.1:9000] [--console 127.0.0.1:8090]
SPDX-License-Identifier: MIT
"""
import argparse
import asyncio
import base64
import json
import os
import socket
import sys
import time
import urllib.parse
import urllib.request


def lan_ips():
    ips = set()
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ips.add(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            ips.add(info[4][0])
    except OSError:
        pass
    return sorted(ip for ip in ips if not ip.startswith("127."))


async def pipe(reader, writer, label, stats):
    try:
        while True:
            data = await reader.read(65536)
            if not data:
                break
            stats[label] = stats.get(label, 0) + len(data)
            writer.write(data)
            await writer.drain()
    except (ConnectionError, OSError):
        pass
    finally:
        try:
            writer.close()
        except Exception:
            pass


async def handle_phone(preader, pwriter, unit_host, unit_port):
    peer = pwriter.get_extra_info("peername")
    try:
        ureader, uwriter = await asyncio.open_connection(unit_host, unit_port)
    except OSError as e:
        print(f"[bridge] phone {peer} connected but the unit is not reachable at {unit_host}:{unit_port}: {e}")
        pwriter.close()
        return
    sock = pwriter.get_extra_info("socket")
    if sock is not None:
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    print(f"[bridge] phone {peer[0]}:{peer[1]} <-> unit {unit_host}:{unit_port}")
    stats = {}
    t0 = time.time()
    await asyncio.gather(pipe(preader, uwriter, "up", stats), pipe(ureader, pwriter, "down", stats))
    dt = max(time.time() - t0, 0.001)
    print(f"[bridge] phone {peer[0]} disconnected after {dt:.0f} s, {stats.get('up', 0) / 1024:.0f} KB up")


def twilio_send(to, text):
    sid, tok, frm = os.environ.get("TWILIO_SID"), os.environ.get("TWILIO_TOKEN"), os.environ.get("TWILIO_FROM")
    url = f"https://api.twilio.com/2010-04-01/Accounts/{sid}/Messages.json"
    body = urllib.parse.urlencode({"To": to, "From": frm, "Body": text[:1500]}).encode()
    req = urllib.request.Request(url, data=body, method="POST")
    req.add_header("Authorization", "Basic " + base64.b64encode(f"{sid}:{tok}".encode()).decode())
    with urllib.request.urlopen(req, timeout=15) as r:
        return json.loads(r.read().decode()).get("sid", "?")


async def outbox_loop(console):
    if not all(os.environ.get(k) for k in ("TWILIO_SID", "TWILIO_TOKEN", "TWILIO_FROM")):
        print("[bridge] SMS gateway off (set TWILIO_SID, TWILIO_TOKEN, TWILIO_FROM to enable)")
        return
    print("[bridge] SMS gateway on: outbox messages are also sent through Twilio")
    last = None
    while True:
        await asyncio.sleep(1.0)
        try:
            with urllib.request.urlopen(f"http://{console}/api/outbox", timeout=3) as r:
                seq, to, text = (r.read().decode("utf-8", "replace").split("\n") + ["", "", ""])[:3]
        except OSError:
            continue
        if last is None:
            last = seq            # do not resend what was there before the bridge started
            continue
        if seq == last or seq == "0" or not to.strip():
            continue
        last = seq
        for num in [n.strip() for n in to.split(",") if n.strip()]:
            try:
                msid = await asyncio.get_running_loop().run_in_executor(None, twilio_send, num, text)
                print(f"[bridge] message #{seq} sent to {num} via Twilio ({msid})")
            except Exception as e:  # network or API error: report, keep going
                print(f"[bridge] Twilio send to {num} failed: {e}")


async def main():
    ap = argparse.ArgumentParser(description="RiderSOS phone relay and SMS gateway")
    ap.add_argument("--listen", type=int, default=7000)
    ap.add_argument("--unit", default="127.0.0.1:9000")
    ap.add_argument("--console", default="127.0.0.1:8090")
    a = ap.parse_args()
    uh, up = a.unit.rsplit(":", 1)
    server = await asyncio.start_server(lambda r, w: handle_phone(r, w, uh, int(up)), "0.0.0.0", a.listen)
    ips = lan_ips()
    print("RiderSOS bridge")
    print(f"  phone app -> unit address: {', '.join(f'{ip}:{a.listen}' for ip in ips) or '<this-pc-ip>:' + str(a.listen)}")
    print(f"  unit sensor link: {a.unit}    console: http://{a.console}")
    print("  (phone and laptop on the same Wi-Fi; allow Python through Windows Firewall on private networks)")
    async with server:
        await asyncio.gather(server.serve_forever(), outbox_loop(a.console))


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        sys.exit(0)
