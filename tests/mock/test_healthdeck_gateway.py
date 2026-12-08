#!/usr/bin/env python3
"""Mock HSFZ gateway to host-test health_scan_run (NO CAR). Answers UDS 19 02 AF (DME 2 DTCs, others 0)
plus the DME's standard-OBD extras: readiness (01 01), freeze-frame (mode 02) and VIN (mode 09 02).
Asserts the formatted report. Usage: test_healthdeck_gateway.py <binary>."""
import re, socket, struct, subprocess, sys, threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./health-test"

# per-ECU UDS reply for 19 02 AF: [59 02 mask] + records(dtc3 + status)
REPLY = {
    0x12: bytes([0x59, 0x02, 0xAF, 0x12, 0x34, 0x56, 0x2F, 0x11, 0x22, 0x33, 0x2F]),  # 2 codes
    0x18: bytes([0x59, 0x02, 0xAF]),  # 0
    0x29: bytes([0x59, 0x02, 0xAF]),  # 0
    0x43: bytes([0x59, 0x02, 0xAF]),  # 0
    0x44: bytes([0x59, 0x02, 0xAF]),  # 0
    0x60: bytes([0x59, 0x02, 0xAF]),  # 0 (cluster)
    0x10: bytes([0x59, 0x02, 0xAF]),  # 0 (gateway)
}   # ECUs not in this dict (ACSM, LMV, ...) return NRC -> "read refused" (expected on the mock)
# DME standard-OBD extras (service id echoed back as 0x41/0x42/0x49)
READINESS = bytes([0x41, 0x01, 0x00, 0x07, 0x21, 0x20])  # MIL off, 0 DTC; 5 monitors supported, 1 incomplete -> ready 4/5
FF = {  # mode-02 freeze-frame, frame 0: [42 PID 00] + data
    0x02: bytes([0x03, 0x00]),  # DTC that set the frame -> P0300
    0x0C: bytes([0x0D, 0x48]),  # RPM raw 3400 -> 850
    0x0D: bytes([0x00]),        # speed 0 km/h
    0x05: bytes([0x5A]),        # coolant 90-40 = 50 C
    0x04: bytes([0x33]),        # load 51*100/255 = 20 %
}
VIN = bytes([0x49, 0x02, 0x01]) + b"WBA00000000000000"
IDENT = {  # per-ECU 22 F1xx -> 62 F1 xx + data (DME only; others NRC -> "?")
    0x12: {0xF187: b"8692339", 0xF195: bytes([0x00, 0x74])},  # P/N ASCII, SW BCD -> hex path "0074"
}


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


REFUSER = 0x76          # a unit that is fitted but answers the fault read with its own refusal
ASKED = set()        # addresses that got a fault-memory request in the current run


def run(extra):
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(15)
    port = srv.getsockname()[1]

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(10)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu, uds = req[1], req[2:]
                    rep = None
                    if uds[:2] == bytes([0x19, 0x02]):
                        ASKED.add(ecu)
                    if uds[:3] == bytes([0x19, 0x02, 0xAF]) and ecu in REPLY:
                        rep = REPLY[ecu]
                    elif uds[:2] == bytes([0x19, 0x02]) and ecu == REFUSER:
                        rep = bytes([0x7F, 0x19, 0x31])           # this unit exists and refuses the read itself
                    elif uds[:2] == bytes([0x19, 0x02]):
                        rep = bytes([0x7F, 0x19, 0x25])           # a unit the car does not have: 'no response', as the cable-free link reports it
                    elif ecu == 0x12 and uds[:2] == bytes([0x01, 0x01]):
                        rep = READINESS
                    elif ecu == 0x12 and uds[0] == 0x02 and len(uds) >= 3 and uds[1] in FF:
                        rep = bytes([0x42, uds[1], 0x00]) + FF[uds[1]]
                    elif ecu == 0x12 and uds[:2] == bytes([0x09, 0x02]):
                        rep = VIN
                    elif uds[0] == 0x22 and len(uds) >= 3:
                        did = (uds[1] << 8) | uds[2]
                        if ecu in IDENT and did in IDENT[ecu]:
                            rep = bytes([0x62, uds[1], uds[2]]) + IDENT[ecu][did]
                        elif ecu == 0x29 and did == 0xDBDF:            # brake pads: front OK(0), rear WORN(1)
                            rep = bytes([0x62, 0xDB, 0xDF, 0x00, 0x01])
                    if rep is None:
                        rep = bytes([0x7F, uds[0], 0x31])
                    conn.sendall(frame(2, req))
                    conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    ASKED.clear()
    threading.Thread(target=gw, daemon=True).start()
    r = subprocess.run([BIN, "--host", "127.0.0.1", "--port", str(port)] + extra,
                       capture_output=True, text=True, timeout=20)
    out = r.stdout or ""
    srv.close()
    return out, set(ASKED)


def main():
    import os
    if os.path.exists("units.prefs"):
        os.remove("units.prefs")
    out, asked_full = run([])
    print("---- report ----\n" + out.strip() + "\n----------------")

    checks = [
        ("DME 2 codes, # mark", "# Engine (DME): 2 codes" in out),
        ("code 123456",    "123456 st2F" in out),
        ("code 112233",    "112233 st2F" in out),
        ("clean EGS hidden",   "Trans (EGS): 0 codes" not in out and "0 codes" not in out),
        ("silent ECUs hidden", "read refused" not in out and "no response" not in out),
        ("summary line",   out.startswith("Scanned  8 ECUs:  1 with faults,")),   # the seven that answer + the one that refuses; absent units are not counted on a first scan
        ("summary adds up", (lambda m: m is not None and int(m.group(1)) == 6 and int(m.group(2)) == 1)(
            re.search(r"faults, +(\d+) clean, +(\d+) no answer", out))),
        ("a unit that refuses the read counts as fitted (no answer), absent ones do not", "1 no answer" in out),
        ("first-scan note", "first scan: checked which units this car has" in out),
        ("readiness",      "Readiness: MIL off" in out and "ready 4/5" in out),
        ("readiness 0DTC", "0 stored DTCs" in out),
        ("freeze DTC",     "Freeze-frame @ P0300" in out),
        ("freeze RPM",     "RPM 850" in out),
        ("freeze coolant", "Coolant 50 C" in out),
        ("freeze load",    "Load 20 %" in out),
        ("VIN",            "VIN: WBA00000000000000" in out),
        ("ident header",   "ECU identity" in out),
        ("DME P/N + SW",   "# Engine (DME): P/N=8692339 SW=0074" in out),
        ("silent ident hidden", "P/N=? SW=?" not in out),
        ("brake pads",     "Brake pads: front OK, rear WORN" in out),
    ]
    PRIMARY = {0x12, 0x13, 0x18, 0x29, 0x40, 0x01, 0x30, 0x19, 0x60, 0x10, 0x5E, 0x07}
    ORDER = [0x12, 0x18, 0x29, 0x40, 0x01, 0x30, 0x19, 0x60, 0x10, 0x5E, 0x07, 0x13]   # engine unit 2 last (2026-12-09)
    if os.path.exists("units.prefs"):
        os.remove("units.prefs")
    pout, asked_primary = run(["--primary"])
    print("primary scan asked:", " ".join("%02X" % x for x in sorted(asked_primary)))
    checks += [
        ("full scan line", "Full scan" in out),
        ("full scan asks more than the primary units", len(asked_full) > 40),
        ("primary scan line", "Primary scan" in pout),
        ("primary scan asks exactly the twelve primary units", asked_primary == PRIMARY),
        ("primary scan still finds the engine faults", "# Engine (DME): 2 codes" in pout),
    ]
    fails = [n for n, ok in checks if not ok]
    for n, ok in checks:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n" + ("ALL CHECKS PASSED" if not fails else f"{len(fails)} FAILED"))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
