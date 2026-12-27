#!/usr/bin/env python3
"""Mock HSFZ gateway to host-test trackdeck_data (NO CAR). Serves the gauge DIDs with fixed raw values
(so decoded outputs are known) + OBD rpm fixed + OBD speed RAMPING with wall-clock, to drive the drag
timer through 0-60 / 0-100 / quarter-mile. Then asserts the decoded gauges + timer results.

Usage: python3 test_trackdeck_gateway.py <trackdeck-test-binary>
Frame = >IH(len,ctrl) + body ; request body = [0xF4, ecu, uds...] ; reply body = [ecu, 0xF4, uds-reply...].
"""
import re, socket, struct, subprocess, sys, threading, time

BIN = sys.argv[1] if len(sys.argv) > 1 else "./trackdeck-test"

DID = {   # MG1: only oil press (DME 0xF02C) + trans temp (EGS 0xda12) are direct DID reads now
    0xF02C: bytes([0, 0, 0, 0, 0, 0, 0x09, 0xC4, 0, 0, 0, 0]),  # P_OEL_IST @6 = 2500 hPa -> oil 2.50 bar
    0x586F: bytes([0x09, 0xC4]),  # OELDRUCK s16 hPa = 2500 -> oil 2.50 bar (plain read used since 2026-12-04)
    0xDA12: bytes([0, 138]),      # gearbox unit GETRIEBEOELTMEPERATUR s16 138-48 -> trans 90.0 C
    0x5822: bytes([165]),         # engine oil temperature u8 165-60 -> 105.0 C
    0x4205: (25600).to_bytes(2, "big"),   # charge pressure 2000 hPa absolute (25600 * 20 / 256)
}
RPM_RAW = bytes([0x5D, 0xC0])     # 24000 -> 6000 rpm
OBD = {   # MG1: gauges (coolant/IAT/timing/boost/AFR/rail) moved to OBD + the tune PIDs
    0x05: bytes([126]),           # coolant A-40 -> 86.0 C (cool_dC 860)
    0x0F: bytes([67]),            # IAT A-40 -> 27.0 C (iat_dC 270)
    0x0E: bytes([158]),           # timing (A-128)/2 -> 15.0 deg (ddeg 150)
    0x33: bytes([100]),           # ambient 100 kPa; with 22 4205 = 2000 hPa -> boost (2000-1000)*29/20 = 1450 cpsi
    0x34: bytes([0x80, 0x00, 0, 0]),  # equiv ratio 32768 -> AFR 14.70 (afr_x100 1470)
    0x23: bytes([0x05, 0xDC]),    # fuel rail 1500 -> 15000 kPa = 150.00 bar (rail_cbar 15000)
    0x04: bytes([0x33]),          # 51  -> engine load 20.0%
    0x11: bytes([0x66]),          # 102 -> throttle 40.0%
    0x10: bytes([0x09, 0xC4]),    # 2500 -> MAF 25.00 g/s
    0x06: bytes([0x90]),          # 144 -> STFT +12.5%
    0x07: bytes([0x70]),          # 112 -> LTFT -12.5%
}


GROUP_OK = True            # False: the unit refuses several PIDs in one request
COUNT = {"g01": 0}


def frame(ctrl, body):
    return struct.pack(">IH", len(body), ctrl) + body


def exact(c, n):
    o = b""
    while len(o) < n:
        d = c.recv(n - len(o))
        if not d:
            raise EOFError
        o += d
    return o


def run_once(secs=12, shift=5500, reset_at=0):
    """Serve one poller run against a fresh mock gateway (speed ramps 50 km/h/s, caps at 250);
    return the parsed key=val dict."""
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(secs + 20)
    port = srv.getsockname()[1]
    start = [None]

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(secs + 15)
            start[0] = time.monotonic()
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu, uds = req[1], req[2:]
                    rep = None
                    if uds[0] == 0x22 and len(uds) >= 3:
                        did = (uds[1] << 8) | uds[2]
                        if did in DID:
                            rep = bytes([0x62, uds[1], uds[2]]) + DID[did]
                    elif uds[0] == 0x01 and len(uds) > 2:                # several PIDs in one request
                        COUNT["g01"] += 1
                        el_ms = (time.monotonic() - start[0]) * 1000.0
                        raws = dict(OBD); raws[0x0C] = RPM_RAW; raws[0x0D] = bytes([min(250, int(el_ms / 20))])
                        if GROUP_OK and all(p in raws for p in uds[1:]):
                            rep = bytes([0x41]) + b"".join(bytes([p]) + raws[p] for p in uds[1:])
                        else:
                            rep = bytes([0x7F, 0x01, 0x13])
                    elif uds[0] == 0x01 and len(uds) >= 2:
                        if uds[1] == 0x0C:
                            rep = bytes([0x41, 0x0C]) + RPM_RAW
                        elif uds[1] == 0x0D:
                            el_ms = (time.monotonic() - start[0]) * 1000.0
                            sp = min(250, int(el_ms / 20))     # 50 km/h per second, cap 250
                            rep = bytes([0x41, 0x0D, sp])
                        elif uds[1] in OBD:
                            rep = bytes([0x41, uds[1]]) + OBD[uds[1]]
                    if rep is None:
                        rep = bytes([0x7F, uds[0], 0x31])
                    conn.sendall(frame(2, req))                 # ack (client ignores ctrl!=1)
                    conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    threading.Thread(target=gw, daemon=True).start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--secs", str(secs), "--shift", str(shift)]
    if reset_at:
        args += ["--reset-at", str(reset_at)]
    r = subprocess.run(args, capture_output=True, text=True, timeout=secs + 20)
    line = (r.stdout or "").strip()
    srv.close()
    print("frame:", line)
    if r.stderr.strip():
        print("stderr:", r.stderr.strip())
    return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}


def main():
    def g(kv, k):
        return kv.get(k, -999999)

    # --- Scenario 1: full run. Gauges decode; speed ramps 0->250 so its min/max must WIDEN. ---
    global GROUP_OK
    print("== scenario 1: full run (decode + timer + min/max widen) ==")
    a = run_once(secs=12, shift=5500)
    g1 = COUNT["g01"]
    checks = [
        ("connected",     g(a, "connected") == 1),
        ("boost 14.50psi (MAP)", g(a, "boost_cpsi") == 1450),
        ("AFR 14.70",      g(a, "afr_x100") == 1470),
        ("coolant 86.0",   g(a, "cool_dC") == 860),
        ("trans 90.0",     g(a, "trans_dC") == 900),
        ("IAT 27.0",       g(a, "iat_dC") == 270),
        ("oil 2.50bar",    g(a, "oilp_cbar") == 250),
        ("oil temp 105.0", g(a, "oilt_dC") == 1050),
        ("rail 150.0bar",  g(a, "rail_cbar") == 15000),
        ("timing 15.0",    g(a, "timing_ddeg") == 150),
        ("rpm 6000",       g(a, "rpm") == 6000),
        ("0-100 measured", g(a, "t_0_100_ms") > 0),
        ("0-60 measured",  g(a, "t_0_60_ms") > 0),
        ("quarter done",   g(a, "t_quarter_ms") > 0),
        ("timer DONE",     g(a, "timer_state") == 3),
        ("trap >= 200",    g(a, "quarter_trap_kph") >= 200),
        ("shift = 5",      g(a, "shift") == 5),
        ("g measured",     g(a, "long_peak_mg") > 0),
        ("load 20.0%",     g(a, "load_pct_x10") == 200),
        ("throttle 40.0%", g(a, "tps_pct_x10") == 400),
        ("MAF 25.00g/s",   g(a, "maf_cgs") == 2500),
        ("STFT +12.5%",    g(a, "stft_pct_x10") == 125),
        ("LTFT -12.5%",    g(a, "ltft_pct_x10") == -125),
        # min/max: speed swept 0->250 => lo low, hi at the 250 cap; constant signals stay tight
        ("speed seen",         g(a, "speed_seen") == 1),
        ("speed min low",      0 <= g(a, "speed_lo") <= 5),
        ("speed max 250 (cap)", g(a, "speed_hi") == 250),
        ("rpm min==max==6000", g(a, "rpm_lo") == 6000 and g(a, "rpm_hi") == 6000),
        ("boost min==max==1450", g(a, "boost_lo") == 1450 and g(a, "boost_hi") == 1450),
        ("cool min==max==860", g(a, "cool_lo") == 860 and g(a, "cool_hi") == 860),
    ]

    # --- Scenario 2: reset at 7 s, after speed has capped at 250 (>=5 s). Post-reset only 250 seen. ---
    print("\n== scenario 2: reset at 7s (clears history; speed already capped at 250) ==")
    b = run_once(secs=9, shift=5500, reset_at=7)
    checks += [
        ("R connected",            g(b, "connected") == 1),
        ("R speed seen after reset", g(b, "speed_seen") == 1),
        ("R speed min 250 (post-reset)", g(b, "speed_lo") == 250),
        ("R speed max 250 (ramp wiped)", g(b, "speed_hi") == 250),
        ("R rpm re-seeded min==max", g(b, "rpm_lo") == 6000 and g(b, "rpm_hi") == 6000),
    ]

    print("\n== scenario 3: the unit refuses several PIDs in one request ==")
    COUNT["g01"] = 0
    GROUP_OK = False
    c = run_once(secs=6, shift=5500)
    GROUP_OK = True
    print("grouped requests: answered run", g1, "refused run", COUNT["g01"])
    checks += [
        ("grouped requests in use", g1 >= 20),
        ("G connected", g(c, "connected") == 1),
        ("G one attempt, then single requests", COUNT["g01"] == 1),
        ("G rpm 6000", g(c, "rpm") == 6000),
        ("G boost / AFR / coolant", g(c, "boost_cpsi") == 1450 and g(c, "afr_x100") == 1470 and g(c, "cool_dC") == 860),
        ("G trims", g(c, "stft_pct_x10") == 125 and g(c, "ltft_pct_x10") == -125),
        ("G oil 2.50bar / trans 90.0", g(c, "oilp_cbar") == 250 and g(c, "trans_dC") == 900),
    ]

    fails = [n for n, ok in checks if not ok]
    print()
    for n, ok in checks:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n" + ("ALL CHECKS PASSED" if not fails else f"{len(fails)} CHECK(S) FAILED"))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
