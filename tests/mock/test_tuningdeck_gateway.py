#!/usr/bin/env python3
"""Mock HSFZ gateway to host-test tuning_data (TuningDeck, MG1 — NO CAR). Serves the two DME omnibus
DIDs (0x4000, 0xF02C) + the single target/actual DIDs + per-cyl misfire DIDs + OBD 01 33 (baro) / 0C
(rpm), with crafted raw bytes so the integer decode lands on known round numbers, then asserts the
decoded frame + session min/max + reset. Signal map: the project notes.

Usage: python3 test_tuningdeck_gateway.py <tuning-test-binary>
Frame = >IH(len,ctrl) + body ; request body = [0xF4, ecu, uds...] ; reply body = [ecu, 0xF4, uds-reply...].
"""
import re, socket, struct, subprocess, sys, threading, time

BIN = sys.argv[1] if len(sys.argv) > 1 else "./tuning-test"


def put16(buf, off, val):
    buf[off] = (val >> 8) & 0xFF
    buf[off + 1] = val & 0xFF


def put32(buf, off, val):
    buf[off] = (val >> 24) & 0xFF; buf[off + 1] = (val >> 16) & 0xFF
    buf[off + 2] = (val >> 8) & 0xFF; buf[off + 3] = val & 0xFF


# ---- DID 0x4000 (MG1 MESSWERTE) 56-byte block ----
p4000 = bytearray(56)
put16(p4000, 6, 12000)    # NMOT /2          -> rpm 6000
p4000[14] = 100           # TIA  *0.75-48    -> iat 27.0 C (dC 270)
put16(p4000, 15, 3631)    # TCO  raw-2731    -> coolant 90.0 C (dC 900)
put16(p4000, 17, 150)     # IGA  *0.1        -> timing act 15.0 (ddeg 150)
put16(p4000, 23, 600)     # TQI  *0.5 -> dNm -> torque tgt 300.0 Nm (dNm 3000)
put16(p4000, 25, 700)     # VB   *20mV       -> batt 14.00 V (cV 1400)
for i in range(6):        # KLOPF /1311 (u32) -> knock 50,100,150,200,250,300 mV*ms
    put32(p4000, 31 + 4 * i, 1311 * 50 * (i + 1))

# ---- DID 0xF02C (12 bytes): oil temp + oil press tgt/act ----
pf02c = bytearray(12)
put16(pf02c, 2, 160)      # TOEL raw-60      -> oil temp 100 C
put16(pf02c, 4, 5000)     # P_OEL_SOLL *0.1 kPa -> 5.00 bar (cbar 500)  [target: F02C-only]
put16(pf02c, 6, 2500)     # P_OEL_IST  hPa      -> 2.50 bar (cbar 250)  [actual: F075 overrides below]

# ---- DID 0xF075 (8 bytes): PRIMARY oil block — off3 press (hPa), off5 temp (deci-Kelvin).
#      Values differ from F02C so the test proves F075 overrides the ACTUAL (temp+press), F02C keeps target. ----
pf075 = bytearray(8)
put16(pf075, 3, 3000)     # OEL_DRK hPa          -> 3.00 bar (cbar 300)
put16(pf075, 5, 3831)     # OEL_TEMP deci-K      -> (3831-2731)/10 = 110 C

MIS_DID = [0x4B23, 0x4B24, 0x4B25, 0x4B30, 0x4B31, 0x4B32, 0x4B33, 0x4B34]
# second engine unit of a V8 (address 0x13): same block, knock slots 1-4 = 350, 400, 450, 500 (cylinders 5-8)
p4000b = bytearray(p4000)
for i in range(6):
    put32(p4000b, 31 + 4 * i, 1311 * 50 * (i + 7) if i < 4 else 0)
UNIT2 = {"asked": 0}
CYLINDERS = 6                                      # scenario D sets 4
MULTI_OK = True                                    # scenario G: the unit refuses several identifiers in one request
UNIT_ID = None                                     # scenario E: a four-cylinder unit type that answers all six counters

# static single-DID raws (u16 big-endian unless the decode is s8/s16)
STATIC16 = {
    0x4AB0: 51200,   # boost tgt *10/256 -> 2000 hPa abs
    0x56C1: 1000,    # rail tgt /5       -> 200 dbar (20.0 bar)
    0x5658: 1000,    # rail act /5       -> 200 dbar
    0x4704: 4096,    # afr tgt *1470/4096 -> 1470 (14.70)
    0x59FD: 20,      # timing tgt s8 *15/2 -> 150 ddeg (15.0)  (served as 1 byte)
    0x5717: 2500,    # torque act s16      -> 2500 dNm (250.0 Nm)
    0x4310: 9000,    # coolant tgt s16 /10 -> 900 dC (90.0)
}
# signed-16 DIDs that must round-trip through two's complement
S16 = {0x554A: -30, 0x5717: 2500, 0x4310: 9000}   # retard -3.0, torque 250.0, coolant 90.0
S8 = {0x59FD: 20}


def did_bytes(did, elapsed, ramp):
    """return the data payload (after 0x62 hi lo) for a UDS 0x22 did, or None."""
    if did == 0x4000:
        return bytes(p4000)
    if did == 0x5822:                                  # oil temperature, raw - 60 -> 110 C
        return bytes([170])
    if did == 0x586F:                                  # oil pressure, hPa -> 3.00 bar
        return bytes([0x0B, 0xB8])
    if did == 0xF150 and UNIT_ID:                      # engine-unit identification (scenario E)
        return bytes(UNIT_ID)
    if did == 0x4205:                                  # boost act (ramps)
        raw = 12800 if (ramp and elapsed >= 2.0) else 25600   # 1000 vs 2000 hPa abs
        return bytes([(raw >> 8) & 0xFF, raw & 0xFF])
    if did == 0x5640:                                  # afr act (ramps)
        raw = 4096 if (ramp and elapsed >= 2.0) else 3482     # 14.70 vs 12.49
        return bytes([(raw >> 8) & 0xFF, raw & 0xFF])
    if did in S8:
        return bytes([S8[did] & 0xFF])
    if did in S16:
        v = S16[did] & 0xFFFF
        return bytes([(v >> 8) & 0xFF, v & 0xFF])
    if did in STATIC16:
        raw = STATIC16[did]
        return bytes([(raw >> 8) & 0xFF, raw & 0xFF])
    if did in MIS_DID:
        if MIS_DID.index(did) >= CYLINDERS:
            return None                                # a four-cylinder engine has no counters 5 and 6
        raw = MIS_DID.index(did) + 1                   # misfire 1..6
        return bytes([(raw >> 8) & 0xFF, raw & 0xFF])
    return None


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


def run_once(secs=4, reset_at=0, ramp=False, trace=None, speed=0, page=0):
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(20)
    port = srv.getsockname()[1]

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(15); t0 = time.monotonic()
            conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)   # avoid Nagle/delayed-ACK stall
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu, uds = req[1], req[2:]
                    el = time.monotonic() - t0
                    rep = None
                    if ecu == 0x13:                               # second engine unit: exists on a V8 only
                        UNIT2["asked"] += 1
                        if CYLINDERS == 8 and uds[:3] == bytes([0x22, 0x40, 0x00]):
                            rep = bytes([0x62, 0x40, 0x00]) + bytes(p4000b)
                        elif CYLINDERS == 8 and uds[:3] == bytes([0x22, 0xF1, 0x50]):
                            rep = bytes([0x62, 0xF1, 0x50]) + bytes(UNIT_ID)
                        else:
                            rep = bytes([0x7F, uds[0], 0x31])
                    elif uds[0] == 0x22 and len(uds) >= 3:
                        did = (uds[1] << 8) | uds[2]
                        if trace is not None and did == 0x4205:
                            raw = 12800 if (ramp and el >= 2.0) else 25600
                            trace.append((round(el, 2), raw * 20 // 256))
                        if len(uds) > 3:                           # several identifiers in one request
                            parts = []
                            for k in range(1, len(uds) - 1, 2):
                                dk = did_bytes((uds[k] << 8) | uds[k + 1], el, ramp)
                                parts.append(None if dk is None else bytes([uds[k], uds[k + 1]]) + dk)
                            if MULTI_OK and all(x is not None for x in parts):
                                rep = bytes([0x62]) + b"".join(parts)
                            else:
                                rep = bytes([0x7F, 0x22, 0x13])
                        else:
                            data = did_bytes(did, el, ramp)
                            if data is not None:
                                rep = bytes([0x62, uds[1], uds[2]]) + data
                    elif uds[0] == 0x01 and len(uds) >= 2:
                        pid = uds[1]
                        if pid == 0x33:
                            rep = bytes([0x41, pid, 100])                  # baro 100 kPa
                        elif pid == 0x0C:
                            rep = bytes([0x41, pid, 0x5D, 0xC0])           # rpm 24000/4 = 6000
                    if rep is None:
                        rep = bytes([0x7F, uds[0], 0x31])
                    conn.sendall(frame(2, req) + frame(1, bytes([ecu, 0xF4]) + rep))  # one segment: no Nagle stall
        except Exception:
            pass

    threading.Thread(target=gw, daemon=True).start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--secs", str(secs)]
    if reset_at:
        args += ["--reset-at", str(reset_at)]
    if speed:
        args += ["--speed", str(speed)]
    if page:
        args += ["--page", str(page)]
    r = subprocess.run(args, capture_output=True, text=True, timeout=secs + 16)
    srv.close()
    kv = {}
    for line in (r.stdout or "").splitlines():
        print(line)
        kv.update({k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)})
    if r.stderr.strip():
        print("stderr:", r.stderr.strip())
    return kv


def main():
    def g(kv, k): return kv.get(k, -999999)

    # expected single-DID decodes, computed with the SAME integer formulas as tuning_data.c
    afr_act = 3482 * 1470 // 4096   # 1249
    print("== scenario A: static (full decode + min/max init) ==")
    a = run_once(secs=4)
    checks = [
        ("A connected",            g(a, "connected") == 1),
        ("A valid: all reads except the removed F02C block (bit 1)", g(a, "valid") == ((1 << 21) - 1) & ~2),
        ("A layout_ok=1",          g(a, "layout_ok") == 1),
        ("A rpm 6000",             g(a, "rpm") == 6000),
        ("A rpm_obd 6000",         g(a, "rpm_obd") == 6000),
        ("A batt 14.00V",          g(a, "batt_cV") == 1400),
        ("A boost tgt 2000 hPa",   g(a, "boost_tgt_hpa") == 2000),
        ("A boost act 2000 hPa",   g(a, "boost_act_hpa") == 2000),
        ("A baro 1000 hPa",        g(a, "baro_hpa") == 1000),
        ("A IAT 27.0C",            g(a, "iat_dC") == 270),
        ("A afr tgt 14.70",        g(a, "afr_tgt_x100") == 1470),
        ("A afr act 12.49",        g(a, "afr_act_x100") == afr_act),
        ("A rail tgt 20.0 bar",    g(a, "rail_tgt_dbar") == 200),
        ("A rail act 20.0 bar",    g(a, "rail_act_dbar") == 200),
        ("A timing tgt 15.0",      g(a, "timing_tgt_ddeg") == 150),
        ("A timing act 15.0",      g(a, "timing_act_ddeg") == 150),
        ("A retard -3.0",          g(a, "retard_ddeg") == -30),
        ("A torque tgt 300.0 Nm",  g(a, "torque_tgt_dNm") == 3000),
        ("A torque act 250.0 Nm",  g(a, "torque_act_dNm") == 2500),
        ("A hp tgt 252",           g(a, "hp_tgt") == 3000 * 6000 // 71210),
        ("A hp act 210",           g(a, "hp_act") == 2500 * 6000 // 71210),
        ("A coolant tgt 90.0",     g(a, "cool_tgt_dC") == 900),
        ("A coolant act 90.0",     g(a, "cool_act_dC") == 900),
        ("A oil press act 3.00 (22 586F)", g(a, "oilp_act_cbar") == 300),
        ("A oil temp 110C (22 5822)",      g(a, "oilt_C") == 110),
        ("A knock1 50",            g(a, "k1") == 50),
        ("A knock6 300",           g(a, "k6") == 300),
        ("A misfire1 1",           g(a, "m1") == 1),
        ("A misfire6 6",           g(a, "m6") == 6),
        ("A rpm min==max==6000",   g(a, "rpm_lo") == 6000 and g(a, "rpm_hi") == 6000),
        ("A boost min==max==2000", g(a, "boost_lo") == 2000 and g(a, "boost_hi") == 2000),
        ("A oilt min==max==110", g(a, "oilt_lo") == 110 and g(a, "oilt_hi") == 110 and g(a, "oilt_seen") == 1),
        ("A knock1 min==max==50",  g(a, "kn1_lo") == 50 and g(a, "kn1_hi") == 50 and g(a, "kn1_seen") == 1),
        ("A hp min==max==210",     g(a, "hp_lo") == 210 and g(a, "hp_hi") == 210),
    ]

    print("\n== scenario B: ramp boost 2000->1000 hPa, afr 12.49->14.70 (min/max widen) ==")
    b = run_once(secs=4, ramp=True)
    checks += [
        ("B connected",             g(b, "connected") == 1),
        ("B boost act now 1000",    g(b, "boost_act_hpa") == 1000),
        ("B boost min 1000 widened", g(b, "boost_lo") == 1000),
        ("B boost max 2000 held",   g(b, "boost_hi") == 2000),
        ("B afr act now 14.70",     g(b, "afr_act_x100") == 1470),
        ("B afr min 12.49 held",    g(b, "afr_lo") == afr_act),
        ("B afr max 14.70",         g(b, "afr_hi") == 1470),
        ("B rpm const min==max",    g(b, "rpm_lo") == 6000 and g(b, "rpm_hi") == 6000),
    ]

    print("\n== scenario C: ramp + reset at 3s (reset clears history) ==")
    tr = []
    c = run_once(secs=5, reset_at=3, ramp=True, trace=tr)
    first2000 = [e for e, h in tr if h == 2000]
    first1000 = [e for e, h in tr if h == 1000]
    print("TRACE boost serves=%d  elapsed[2000]=%s..%s  elapsed[1000]=%s..%s" % (
        len(tr),
        (min(first2000) if first2000 else "-"), (max(first2000) if first2000 else "-"),
        (min(first1000) if first1000 else "-"), (max(first1000) if first1000 else "-")))
    checks += [
        ("C connected",             g(c, "connected") == 1),
        ("C boost min 1000 post-reset", g(c, "boost_lo") == 1000),
        ("C boost max 1000 (2000 wiped)", g(c, "boost_hi") == 1000),
        ("C afr re-seeded min==max", g(c, "afr_lo") == 1470 and g(c, "afr_hi") == 1470),
    ]

    print("== scenario D: four-cylinder engine (misfire counters 5 and 6 never answer) ==")
    global CYLINDERS
    CYLINDERS = 4
    d = run_once(secs=6)
    CYLINDERS = 6
    checks += [
        ("A six cylinders: none of the six marked absent, 7 and 8 absent", g(a, "cyl_absent") == 0xC0),
        ("A six cylinders: the second engine unit is never asked", UNIT2["asked"] == 0),
        ("D four cylinders: 5 and 6 marked absent", g(d, "cyl_absent") & 0x3F == 0x30),
        ("D misfire 4 still read", g(d, "m4") == 4),
    ]

    print("== scenario E: four-cylinder unit type 0F2426 that answers all six misfire counters ==")
    global UNIT_ID
    UNIT_ID = [0x0F, 0x24, 0x26]
    e = run_once(secs=5)
    UNIT_ID = None
    checks += [
        ("E four cylinders from the identification: 5 to 8 marked absent", g(e, "cyl_absent") == 0xF0),
        ("E misfire 6 is answered by the unit all the same", g(e, "m6") == 6),
    ]

    print("== scenario J: V8, two engine units (identification 0F2460) ==")
    UNIT_ID = [0x0F, 0x24, 0x60]; CYLINDERS = 8
    j0 = run_once(secs=5)
    j2 = run_once(secs=5, speed=2, page=1)
    j2live = run_once(secs=5, speed=2, page=0)
    asked_live = UNIT2["asked"]
    UNIT_ID = None; CYLINDERS = 6
    for name, j in (("J speed 0", j0), ("J knock page, speed 2", j2)):
        checks += [
            (name + ": eight cylinders, none absent", g(j, "cylinders") == 8 and g(j, "cyl_absent") == 0),
            (name + ": knock 1-4 from the first unit", [g(j, "k%d" % n) for n in (1, 2, 3, 4)] == [50, 100, 150, 200]),
            (name + ": knock 5-8 from the second unit", [g(j, "k%d" % n) for n in (5, 6, 7, 8)] == [350, 400, 450, 500]),
            (name + ": misfire counters 1-8", [g(j, "m%d" % n) for n in range(1, 9)] == list(range(1, 9))),
            (name + ": second unit fresh, peak of cylinder 8 kept", g(j, "valid_u2") == 1 and g(j, "kn8_hi") == 500),
        ]
    checks += [("J live page, speed 2: the second unit is left alone", g(j2live, "valid_u2") == 0),
               ("J live page, speed 2: live values unchanged", g(j2live, "boost_act_hpa") == g(a, "boost_act_hpa") and g(j2live, "rpm") == 6000)]

    print("== scenarios F-I: speed modes ==")
    global MULTI_OK
    f1 = run_once(secs=5, speed=1)
    f2 = run_once(secs=5, speed=2)
    f3 = run_once(secs=5, speed=3)
    MULTI_OK = False
    f4 = run_once(secs=6, speed=3)
    MULTI_OK = True
    for name, f in (("F speed 1", f1), ("G speed 2", f2), ("H speed 3", f3), ("I speed 3, refused", f4)):
        checks += [
            (name + ": boost, AFR, rail, retard, torque as in mode 0",
             g(f, "boost_act_hpa") == g(a, "boost_act_hpa") and g(f, "afr_act_x100") == g(a, "afr_act_x100") and
             g(f, "rail_act_dbar") == g(a, "rail_act_dbar") and g(f, "retard_ddeg") == g(a, "retard_ddeg") and
             g(f, "torque_act_dNm") == g(a, "torque_act_dNm")),
            (name + ": targets as in mode 0",
             g(f, "boost_tgt_hpa") == g(a, "boost_tgt_hpa") and g(f, "rail_tgt_dbar") == g(a, "rail_tgt_dbar") and
             g(f, "afr_tgt_x100") == g(a, "afr_tgt_x100") and g(f, "timing_tgt_ddeg") == g(a, "timing_tgt_ddeg")),
            (name + ": oil and coolant target still read", g(f, "oilt_C") == 110 and g(f, "oilp_act_cbar") == 300 and g(f, "cool_tgt_dC") == g(a, "cool_tgt_dC")),
            (name + ": rate measured", g(f, "rate_x10") > 0),
        ]
    checks += [
        ("F speed 1: misfire counters still read on the live page", g(f1, "m1") == 1 and g(f1, "m6") == 6),
        ("H speed 3: seven values per request in use", g(f3, "multi") == 7),
        ("I speed 3 refused: fell back to single requests", g(f4, "multi") == 0),
    ]

    fails = [n for n, ok in checks if not ok]
    print()
    for n, ok in checks:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n" + ("ALL CHECKS PASSED" if not fails else f"{len(fails)} CHECK(S) FAILED"))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
