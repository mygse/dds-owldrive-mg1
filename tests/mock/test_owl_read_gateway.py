#!/usr/bin/env python3
"""Mock HSFZ gateway + harness for the shared reader owl_read (package 29, NO CAR).

Serves every source owl_read.c uses with crafted raw bytes whose integer decode is known, LOGS every request it
receives, runs the C driver (build/src/owl_read_test_main.c) with different want masks and asserts:
  - all 28 values from their primary source and from their fallback source, targets, min/max + reset, peak boost,
    freshness expiry after the page stops wanting a value, knock / misfire / cylinder detection (6, 8, 4 cyl);
  - values the page does not want are NOT requested (asserted on the request log);
  - only services 22 and 01 are ever sent; no request is longer than 16 bytes (cable-free link limit).
Switches: refuse the 22 4000 block, refuse grouped requests, stay silent on single DIDs, unknown engine-unit type,
gearbox unit refuses its temperature, V8 second engine unit, four-cylinder counters.

Usage: python3 test_owl_read_gateway.py <owl-read-test-binary>
Frame = >IH(len,ctrl) + body ; request body = [0xF4, ecu, uds...] ; reply body = [ecu, 0xF4, uds-reply...].
Expected numbers use the same integer formulas as owl_read.c (C division truncates toward zero; cdiv below).
"""
import re, socket, struct, subprocess, sys, threading, time

BIN = sys.argv[1] if len(sys.argv) > 1 else "./owl-read-test"

(RPM, SPEED, GEAR, BOOST, PEAK, IAT, MAF, THROTTLE, LOAD, AMBIENT, AFR, LAMBDA, RAIL, STFT, LTFT, TIMING,
 KR, TORQUE, POWER, COOLANT, OILT, OILP, TRANS, BATT, ACCL, ACCQ, CAMIN, CAMEX, PEDAL) = range(29)
NAMES = ["RPM", "SPEED", "GEAR", "BOOST", "PEAK_BOOST", "IAT", "MAF", "THROTTLE", "LOAD", "AMBIENT", "AFR", "LAMBDA",
         "RAIL", "STFT", "LTFT", "TIMING", "KNOCK_RETARD", "TORQUE", "POWER", "COOLANT", "OIL_TEMP", "OIL_PRESS",
         "TRANS", "BATTERY", "ACC_LONG", "ACC_LAT", "CAM_IN", "CAM_EX", "PEDAL"]
ALL = (1 << 29) - 1
TGT = (1 << BOOST) | (1 << AFR) | (1 << LAMBDA) | (1 << RAIL) | (1 << TIMING) | (1 << TORQUE) | (1 << POWER) | (1 << COOLANT)


def bit(*ids):
    m = 0
    for i in ids:
        m |= 1 << i
    return m


def cdiv(a, b):                     # C integer division (truncates toward zero)
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


def be16(v):
    v &= 0xFFFF
    return bytes([v >> 8, v & 0xFF])


def put16(buf, off, v):
    buf[off:off + 2] = be16(v)


def put32(buf, off, v):
    buf[off:off + 4] = v.to_bytes(4, "big")


# ---- 22 4000 block (layout as tuning_data.c / engine_data.c) ----
p4000 = bytearray(56)
put16(p4000, 6, 12000)       # rpm /2 -> 6000
put16(p4000, 10, 1600)       # cam in  *25/16 -> 2500 centi-deg
put16(p4000, 12, -800)       # cam ex  *25/16 -> -1250
p4000[14] = 100              # intake  *75/10-480 -> 270
put16(p4000, 15, 3631)       # coolant -2731 -> 900
put16(p4000, 17, 150)        # timing  -> 150
put16(p4000, 19, 6400)       # throttle *5/64 -> 500
put16(p4000, 23, 600)        # torque request *5 -> 3000 deci-Nm
put16(p4000, 25, 700)        # battery *2 -> 1400 centi-V
for i in range(6):
    put32(p4000, 31 + 4 * i, 1311 * 50 * (i + 1))     # knock 50..300
p4000b = bytearray(p4000)                              # V8 second unit: knock slots 1-4 = 350..500
for i in range(6):
    put32(p4000b, 31 + 4 * i, 1311 * 50 * (i + 7) if i < 4 else 0)

MIS_DID = [0x4B23, 0x4B24, 0x4B25, 0x4B30, 0x4B31, 0x4B32, 0x4B33, 0x4B34]

# ---- plain DIDs (engine unit) ----
DIDS = {
    0x4205: be16(25600),     # 2000 hPa abs -> (2000-1000)*29/20 = 1450 centi-psi
    0x4AB0: be16(51200),     # *10/256 = 2000 hPa -> target 1450
    0x5640: be16(3482),      # AFR 3482*1470/4096 = 1249 ; lambda 3482*125/512 = 850
    0x4704: be16(4096),      # AFR target 1470 ; lambda target 1000
    0x5658: be16(1000),      # rail /5 = 200
    0x56C1: be16(1100),      # rail target 220
    0x59FD: bytes([20]),     # timing target s8*15/2 = 150
    0x554A: be16(-30),       # knock retard -30
    0x5717: be16(2500),      # torque 2500 deci-Nm
    0x4310: be16(9500),      # coolant target /10 = 950
    0x5822: bytes([170]),    # oil temp (170-60)*10 = 1100
    0x4402: be16(200),       # oil temp fallback 200*15/2-480 = 1020
    0x586F: be16(3000),      # oil press /10 = 300
    0x4436: be16(5013),      # oil press fallback (5013-1013)/10 = 400
    0x564F: bytes([4]),      # gear 4
    0x4ABC: be16(2500),      # air mass 2500 deci-kg/h
    0x5532: be16(2000),      # long accel 2000*102/1000 = 204 milli-g
    0x4812: be16(-640),      # lat accel -640*51/320 = -102
    0x4150: bytes(20) + be16(3481),   # gearbox temp from the engine unit: 3481-2731 = 750
    0x5814: be16(6000),      # accelerator pedal 6000*125/1024 = 732 deci-% (73.2 %)
}
OBD = {
    0x0C: be16(20000),       # 5000 rpm (different from the block: proves the source)
    0x0D: bytes([88]),       # 88 km/h
    0x0F: bytes([70]),       # intake 300
    0x10: be16(5000),        # 50 g/s -> 5000*9/25 = 1800 deci-kg/h
    0x11: bytes([128]),      # throttle 128*1000/255 = 501
    0x04: bytes([200]),      # load 784
    0x33: bytes([100]),      # ambient 1000 hPa
    0x34: be16(31130) + bytes([0x80, 0x00]),   # AFR 31130*1470/32768 = 1396 ; lambda 31130*1000>>15 = 950
    0x23: be16(1500),        # rail 1500 deci-bar
    0x06: bytes([138]),      # short trim 78
    0x07: bytes([120]),      # long trim -63
    0x0E: bytes([150]),      # timing (150-128)*5 = 110
    0x05: bytes([125]),      # coolant 850
    0x49: bytes([180]),      # accelerator pedal D 180*1000/255 = 705 deci-%
}
SILENT_DIDS = {0x4ABC, 0x5640, 0x5658, 0x5822, 0x586F, 0x5532, 0x5814}

DEFAULT = dict(block_refuse=False, multi_ok=True, obd_multi_ok=True, silent=False, egs_ok=True,
               unit_id=bytes([0x0F, 0x26, 0xB4]), cylinders=6, speed_ramp=False, boost_ramp=False,
               baro_after=0)   # ambient pressure 01 33: answered from this second on (None = never)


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


def did_data(cfg, did, el):
    if did == 0x4000:
        return None if cfg["block_refuse"] else bytes(p4000)
    if did == 0xF150:
        return cfg["unit_id"]
    if did == 0x4205 and cfg["boost_ramp"] and el >= 2.0:
        return be16(19200)               # 1500 hPa -> 725 centi-psi
    if did in MIS_DID:
        k = MIS_DID.index(did)
        return be16(k + 1) if k < cfg["cylinders"] else None
    return DIDS.get(did)


def obd_data(cfg, pid, el):
    if pid == 0x33 and (cfg["baro_after"] is None or el < cfg["baro_after"]):
        return None                                  # ambient pressure refused (not yet / never)
    if pid == 0x0D and cfg["speed_ramp"]:
        return bytes([min(250, int(el * 10))])    # +10 km/h per second
    return OBD.get(pid)


def run(want=0, want_tgt=0, extras=0, secs=4, reset_at=0, want2=None, switch_at=0, **over):
    cfg = dict(DEFAULT); cfg.update(over)
    log = []                                      # (elapsed, ecu, uds bytes)
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(20)
    port = srv.getsockname()[1]

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(30); t0 = time.monotonic()
            conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu, uds = req[1], bytes(req[2:])
                    el = time.monotonic() - t0
                    log.append((el, ecu, uds))
                    rep = None
                    if ecu == 0x13:                                    # second engine unit (V8 only)
                        if cfg["cylinders"] == 8 and uds == bytes([0x22, 0x40, 0x00]):
                            rep = bytes([0x62, 0x40, 0x00]) + bytes(p4000b)
                    elif ecu == 0x18:                                  # gearbox unit
                        if cfg["egs_ok"] and uds == bytes([0x22, 0xD9, 0xD0]):
                            rep = bytes([0x62, 0xD9, 0xD0, 130])       # (130-40)*10 = 900
                    elif ecu == 0x12 and uds[0] == 0x22 and len(uds) == 3:
                        did = (uds[1] << 8) | uds[2]
                        if cfg["silent"] and did in SILENT_DIDS:
                            conn.sendall(frame(2, req)); continue      # acknowledged, never answered
                        d = did_data(cfg, did, el)
                        if d is not None:
                            rep = bytes([0x62]) + uds[1:3] + d
                    elif ecu == 0x12 and uds[0] == 0x22 and len(uds) > 3:   # several identifiers in one request
                        ids = [(uds[k] << 8) | uds[k + 1] for k in range(1, len(uds) - 1, 2)]
                        datas = [did_data(cfg, i, el) for i in ids]
                        if not cfg["multi_ok"]:
                            rep = bytes([0x7F, 0x22, 0x13])
                        elif any(d is None for d in datas) or (cfg["silent"] and any(i in SILENT_DIDS for i in ids)):
                            rep = bytes([0x7F, 0x22, 0x31])
                        else:
                            rep = bytes([0x62]) + b"".join(be16(i) + d for i, d in zip(ids, datas))
                    elif ecu == 0x12 and uds[0] == 0x01 and len(uds) == 2:
                        d = obd_data(cfg, uds[1], el)
                        if d is not None:
                            rep = bytes([0x41, uds[1]]) + d
                    elif ecu == 0x12 and uds[0] == 0x01 and len(uds) > 2:
                        pids = list(uds[1:])
                        datas = [obd_data(cfg, p, el) for p in pids]
                        if cfg["obd_multi_ok"] and all(d is not None for d in datas):
                            rep = bytes([0x41]) + b"".join(bytes([p]) + d for p, d in zip(pids, datas))
                        else:
                            rep = bytes([0x7F, 0x01, 0x12])
                    if rep is None:
                        rep = bytes([0x7F, uds[0], 0x31])
                    conn.sendall(frame(2, req) + frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    threading.Thread(target=gw, daemon=True).start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--secs", str(secs),
            "--want", hex(want), "--want-tgt", hex(want_tgt), "--extras", str(extras)]
    if reset_at:
        args += ["--reset-at", str(reset_at)]
    if want2 is not None:
        args += ["--want2", hex(want2), "--switch-at", str(switch_at)]
    r = subprocess.run(args, capture_output=True, text=True, timeout=secs + 30)
    srv.close()
    out = {"fin": {}, "pre": {}, "cat": {}}
    for line in (r.stdout or "").splitlines():
        tag = line.split(" ", 1)[0]
        if tag in out:
            out[tag].update({k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)})
    if r.stderr.strip():
        print("stderr:", r.stderr.strip()[:400])
    out["log"] = list(log)
    out["raw"] = r.stdout
    return out


def ids_of(log, after=-1.0):
    """set of 'ecu:svc:id' strings, grouped requests split into their identifiers"""
    s = set()
    for el, ecu, uds in log:
        if el < after:
            continue
        if uds[0] == 0x22:
            for k in range(1, len(uds) - 1, 2):
                s.add("%02X:22:%04X" % (ecu, (uds[k] << 8) | uds[k + 1]))
        elif uds[0] == 0x01:
            for p in uds[1:]:
                s.add("%02X:01:%02X" % (ecu, p))
        else:
            s.add("%02X:%02X:?" % (ecu, uds[0]))
    return s


def d(i):
    return "12:22:%04X" % i


def o(p):
    return "12:01:%02X" % p


ID = d(0xF150)          # the engine-unit identification at connect is always allowed

PRIMARY = {RPM: 6000, SPEED: 88, GEAR: 4, BOOST: 1450, PEAK: 1450, IAT: 270, MAF: 2500, THROTTLE: 500, LOAD: 784,
           AMBIENT: 1000, AFR: cdiv(3482 * 1470, 4096), LAMBDA: cdiv(3482 * 125, 512), RAIL: 200,
           STFT: cdiv(138 * 1000, 128) - 1000, LTFT: cdiv(120 * 1000, 128) - 1000, TIMING: 150, KR: -30,
           TORQUE: 2500, POWER: cdiv(2500 * 6000, 71210), COOLANT: 900, OILT: 1100, OILP: 300, TRANS: 900,
           BATT: 1400, ACCL: cdiv(2000 * 102, 1000), ACCQ: cdiv(-640 * 51, 320), CAMIN: 2500, CAMEX: -1250,
           PEDAL: cdiv(6000 * 125, 1024)}
TARGETS = {BOOST: 1450, AFR: 1470, LAMBDA: 1000, RAIL: 220, TIMING: 150, TORQUE: 3000,
           POWER: cdiv(3000 * 6000, 71210), COOLANT: 950}
FALLBACK = {RPM: 5000, IAT: 300, THROTTLE: cdiv(128 * 1000, 255), TIMING: 110, COOLANT: 850,       # block refused
            MAF: cdiv(5000 * 9, 25), AFR: cdiv(31130 * 1470, 32768), LAMBDA: (31130 * 1000) >> 15,  # silent DIDs
            RAIL: 1500, OILT: 200 * 15 // 2 - 480, OILP: (5013 - 1013) // 10, TRANS: 750,
            PEDAL: cdiv(180 * 1000, 255)}                                                         # pedal DID silent -> 01 49


def main():
    checks = []

    def chk(name, ok, info=""):
        checks.append((name, bool(ok), info))

    def v(r, i, tag="fin"):
        return r[tag].get("v%d" % i, -999999)

    def t(r, i):
        return r["fin"].get("t%d" % i, -999999)

    def fresh(r, i, tag="fin"):
        return (r[tag].get("fresh", 0) >> i) & 1

    all_runs = []

    print("== catalogue self-check ==")
    c = subprocess.run([BIN], capture_output=True, text=True, timeout=10)
    print(c.stdout.strip())
    chk("catalogue: 29 rows, short names <= 9 upper case, ov_format / ov_step / limits", "cat_ok=1" in c.stdout)

    print("== A: everything wanted, targets, knock page; engine unit answers all (primary sources) ==")
    a = run(want=ALL, want_tgt=TGT, extras=1, secs=6); all_runs.append(a)
    chk("A connected, engine unit verified", a["fin"].get("connected") == 1 and a["fin"].get("dme") == 1)
    for i, exp in PRIMARY.items():
        chk("A primary %-12s = %d" % (NAMES[i], exp), v(a, i) == exp and fresh(a, i), "got %d fresh %d" % (v(a, i), fresh(a, i)))
    for i, exp in TARGETS.items():
        chk("A target  %-12s = %d" % (NAMES[i], exp), t(a, i) == exp and (a["fin"].get("tfresh", 0) >> i) & 1, "got %d" % t(a, i))
    chk("A all 29 fresh", a["fin"].get("fresh") == ALL, "fresh=%x" % a["fin"].get("fresh", 0))
    chk("A min == max == value (rpm, oil temp, torque)", all(a["fin"].get("lo%d" % i) == a["fin"].get("hi%d" % i) == PRIMARY[i] for i in (RPM, OILT, TORQUE)))
    chk("A seen = every value except peak boost", a["fin"].get("seen") == ALL & ~bit(PEAK))
    chk("A knock 1-6 = 50..300", [a["fin"].get("k%d" % n) for n in range(1, 7)] == [50, 100, 150, 200, 250, 300])
    chk("A knock min/max of cylinder 6 = 300/300", a["fin"].get("kl6") == 300 and a["fin"].get("kh6") == 300)
    chk("A misfire 1-6 = 1..6", [a["fin"].get("m%d" % n) for n in range(1, 7)] == list(range(1, 7)))
    chk("A six cylinders: ncyl 6, 7+8 absent, knock/misfire fresh 1-6",
        a["fin"].get("ncyl") == 6 and a["fin"].get("cyl_absent") == 0xC0 and a["fin"].get("knock_fresh") == 0x3F and a["fin"].get("misfire_fresh") == 0x3F)
    chk("A six cylinders: second engine unit never asked", not any(e == 0x13 for _, e, _ in a["log"]))
    chk("A rate measured", a["fin"].get("rate", 0) > 0)
    multi22 = [u for _, e, u in a["log"] if u[0] == 0x22 and len(u) > 3]
    multi01 = [u for _, e, u in a["log"] if u[0] == 0x01 and len(u) > 2]
    chk("A grouped 22 requests used, at most 7 identifiers", multi22 and max((len(u) - 1) // 2 for u in multi22) <= 7, "n=%d" % len(multi22))
    chk("A grouped 01 requests used, at most 6 PIDs", multi01 and max(len(u) - 1 for u in multi01) <= 6, "n=%d" % len(multi01))
    chk("A first round: single requests before any group", a["log"] and min(el for el, e, u in a["log"] if len(u) > 3 or (u[0] == 1 and len(u) > 2)) >
        min(el for el, e, u in a["log"] if u == bytes([0x22, 0x40, 0x00])))
    chk("A gearbox fallback 22 4150 not asked while the gearbox answers", d(0x4150) not in ids_of(a["log"]))

    print("== B: engine unit refuses the 22 4000 block -> OBD fallbacks ==")
    b = run(want=ALL, want_tgt=TGT, secs=6, block_refuse=True); all_runs.append(b)
    for i in (RPM, IAT, THROTTLE, TIMING, COOLANT):
        chk("B fallback %-10s = %d (OBD)" % (NAMES[i], FALLBACK[i]), v(b, i) == FALLBACK[i] and fresh(b, i), "got %d" % v(b, i))
    chk("B power from delivered torque + OBD rpm = %d" % cdiv(2500 * 5000, 71210), v(b, POWER) == cdiv(2500 * 5000, 71210) and fresh(b, POWER))
    chk("B block-only values not fresh (battery, cams, torque/power targets)",
        not fresh(b, BATT) and not fresh(b, CAMIN) and not fresh(b, CAMEX) and not ((b["fin"].get("tfresh", 0) >> TORQUE) & 1) and not ((b["fin"].get("tfresh", 0) >> POWER) & 1))
    chk("B the rest unchanged (boost, gear, AFR, oil temp)", all(v(b, i) == PRIMARY[i] for i in (BOOST, GEAR, AFR, OILT)))
    b_late = [u for el, e, u in b["log"] if el > 3.0 and u == bytes([0x01, 0x0C])] + [u for el, e, u in b["log"] if el > 3.0 and u[0] == 1 and 0x0C in u[1:]]
    chk("B OBD rpm asked after the switch", len(b_late) > 0)

    print("== C: engine unit silent on six single values (+ speed ramp) -> fallbacks ==")
    cc = run(want=ALL, want_tgt=TGT, secs=12, silent=True, speed_ramp=True); all_runs.append(cc)
    for i in (MAF, AFR, LAMBDA, RAIL, OILT, OILP, PEDAL):
        chk("C fallback %-10s = %d" % (NAMES[i], FALLBACK[i]), v(cc, i) == FALLBACK[i] and fresh(cc, i), "got %d fresh %d" % (v(cc, i), fresh(cc, i)))
    chk("C acceleration from the speed change (10 km/h per s -> ~283 milli-g)", fresh(cc, ACCL) and 100 <= v(cc, ACCL) <= 800, "got %d" % v(cc, ACCL))
    late = ids_of(cc["log"], after=cc["log"][-1][0] - 3.0)
    chk("C silent values not asked any more in the last 3 s", not any(d(x) in late for x in SILENT_DIDS), str(sorted(x for x in late if x[6:] in ("4ABC", "5640", "5658", "5822", "586F", "5532", "5814"))))
    chk("C AFR target still from the engine unit", t(cc, AFR) == 1470)

    print("== D: grouped requests refused (22 and 01) ==")
    dd = run(want=ALL, want_tgt=TGT, secs=7, multi_ok=False, obd_multi_ok=False); all_runs.append(dd)
    chk("D every value as in A", all(v(dd, i) == PRIMARY[i] for i in PRIMARY), str([NAMES[i] for i in PRIMARY if v(dd, i) != PRIMARY[i]]))
    chk("D targets as in A", all(t(dd, i) == TARGETS[i] for i in TARGETS))
    tail = dd["log"][-1][0] - 2.0
    chk("D no grouped 22 request in the last 2 s (stepped down to singles)", not any(el > tail and u[0] == 0x22 and len(u) > 3 for el, e, u in dd["log"]))
    chk("D exactly one grouped 01 request (switched off at the refusal)", sum(1 for _, e, u in dd["log"] if u[0] == 1 and len(u) > 2) == 1)

    print("== E: gearbox unit refuses its temperature ==")
    e = run(want=bit(TRANS), secs=5, egs_ok=False); all_runs.append(e)
    chk("E gearbox temp %d from the engine unit (22 4150)" % FALLBACK[TRANS], v(e, TRANS) == FALLBACK[TRANS] and fresh(e, TRANS))
    # the reader gives up after 3 failed rounds (tuning_data rule); hsfz_core's own mute already skips the 3rd on the wire
    egs_n = sum(1 for _, ec, _ in e["log"] if ec == 0x18)
    chk("E gearbox unit asked 2-3 times, then left alone (none after 1.5 s)", 2 <= egs_n <= 3 and
        not any(el > 1.5 and ec == 0x18 for el, ec, _ in e["log"]), "asked %d" % egs_n)
    chk("E nothing else requested", ids_of(e["log"]) <= {ID, "18:22:D9D0", d(0x4150)}, str(ids_of(e["log"])))

    print("== F: unknown engine-unit type -> block values start on OBD ==")
    blockfb = bit(RPM, IAT, THROTTLE, TIMING, COOLANT)
    f = run(want=blockfb, secs=4, unit_id=bytes([0x0F, 0x99, 0x99])); all_runs.append(f)
    chk("F identification reported unknown (0)", f["fin"].get("dme") == 0)
    chk("F block never requested", d(0x4000) not in ids_of(f["log"]))
    for i in (RPM, IAT, THROTTLE, TIMING, COOLANT):
        chk("F %-10s = %d from OBD" % (NAMES[i], FALLBACK[i]), v(f, i) == FALLBACK[i] and fresh(f, i))
    f2 = run(want=blockfb | bit(BATT), secs=3, unit_id=bytes([0x0F, 0x99, 0x99])); all_runs.append(f2)
    chk("F2 battery (block only) still read from the block, rpm from OBD", v(f2, BATT) == 1400 and fresh(f2, BATT) and v(f2, RPM) == 5000)

    print("== G: only what is wanted is requested ==")
    subsets = [
        ("gear", bit(GEAR), 0, {ID, d(0x564F)}, bit(GEAR)),
        ("boost", bit(BOOST), 0, {ID, d(0x4205), o(0x33)}, bit(BOOST, PEAK, AMBIENT)),
        ("peak boost", bit(PEAK), 0, {ID, d(0x4205), o(0x33)}, bit(BOOST, PEAK, AMBIENT)),
        ("oil temp", bit(OILT), 0, {ID, d(0x5822)}, bit(OILT)),
        ("power", bit(POWER), 0, {ID, d(0x4000), d(0x5717)}, bit(POWER, TORQUE, RPM)),
        ("lateral", bit(ACCQ), 0, {ID, d(0x4812)}, bit(ACCQ)),
        ("load+trims", bit(LOAD, STFT, LTFT), 0, {ID, o(0x04), o(0x06), o(0x07)}, bit(LOAD, STFT, LTFT)),
        ("afr+target", bit(AFR), bit(AFR), {ID, d(0x5640), d(0x4704)}, bit(AFR)),
        ("coolant target", bit(COOLANT), bit(COOLANT), {ID, d(0x4000), d(0x4310)}, bit(COOLANT)),
        ("pedal", bit(PEDAL), 0, {ID, d(0x5814)}, bit(PEDAL)),
        ("nothing", 0, 0, {ID}, 0),
    ]
    for name, w, wt, allowed, fr in subsets:
        g = run(want=w, want_tgt=wt, secs=3); all_runs.append(g); g["tag"] = name
        got = ids_of(g["log"])
        chk("G %-14s requests only %s" % (name, sorted(allowed - {ID})), got <= allowed and (got >= allowed - {ID} if w else True), str(sorted(got)))
        chk("G %-14s fresh only the wanted (+ its inputs)" % name, (g["fin"].get("fresh", 0) & ~fr) == 0 and (g["fin"].get("fresh", 0) & w) == w,
            "fresh=%x" % g["fin"].get("fresh", 0))
        if name == "nothing":
            chk("G nothing wanted: link kept (connected)", g["fin"].get("connected") == 1)
        if name == "power":
            chk("G power alone = %d" % PRIMARY[POWER], v(g, POWER) == PRIMARY[POWER])
        if name == "coolant target":
            chk("G coolant target = 950", t(g, COOLANT) == 950)
        if name == "pedal":
            chk("G pedal alone = %d deci-%% from 22 5814 (not normalised)" % PRIMARY[PEDAL], v(g, PEDAL) == PRIMARY[PEDAL] and fresh(g, PEDAL), "got %d" % v(g, PEDAL))

    print("== H: min/max, reset, peak boost ==")
    wh = bit(BOOST, PEAK, RPM)
    h1 = run(want=wh, secs=5, boost_ramp=True); all_runs.append(h1)
    chk("H boost now 725 (1500 hPa), min 725, max 1450", v(h1, BOOST) == 725 and h1["fin"].get("lo3") == 725 and h1["fin"].get("hi3") == 1450)
    chk("H peak boost holds 1450", v(h1, PEAK) == 1450)
    h2 = run(want=wh, secs=5, reset_at=3, boost_ramp=True); all_runs.append(h2)
    chk("H2 before reset: peak 1450", v(h2, PEAK, "pre") == 1450)
    chk("H2 after reset: boost min == max == 725, peak 725", h2["fin"].get("lo3") == 725 and h2["fin"].get("hi3") == 725 and v(h2, PEAK) == 725)
    chk("H2 after reset: rpm min/max re-seeded 6000", h2["fin"].get("lo0") == 6000 and h2["fin"].get("hi0") == 6000)

    print("== I: freshness ends when the page stops wanting a value ==")
    i1 = run(want=bit(GEAR, RPM), want2=bit(RPM), switch_at=2, secs=6); all_runs.append(i1)
    chk("I gear fresh before the switch", fresh(i1, GEAR, "pre") == 1)
    chk("I gear no longer fresh 4 s later (3 s hold), value kept", fresh(i1, GEAR) == 0 and v(i1, GEAR) == 4)
    chk("I rpm still fresh", fresh(i1, RPM) == 1 and v(i1, RPM) == 6000)
    chk("I gear not requested after the switch", not any(el > 2.6 and u == bytes([0x22, 0x56, 0x4F]) for el, e, u in i1["log"]) and
        any(el < 2.0 and u == bytes([0x22, 0x56, 0x4F]) for el, e, u in i1["log"]))

    print("== J: V8, two engine units (identification 0F2460) ==")
    j = run(want=bit(RPM), extras=1, secs=6, unit_id=bytes([0x0F, 0x24, 0x60]), cylinders=8); all_runs.append(j)
    chk("J eight cylinders, none absent", j["fin"].get("ncyl") == 8 and j["fin"].get("cyl_absent") == 0)
    chk("J knock 1-4 first unit, 5-8 second unit", [j["fin"].get("k%d" % n) for n in range(1, 9)] == [50, 100, 150, 200, 350, 400, 450, 500])
    chk("J misfire 1-8", [j["fin"].get("m%d" % n) for n in range(1, 9)] == list(range(1, 9)))
    chk("J knock + misfire fresh for all eight", j["fin"].get("knock_fresh") == 0xFF and j["fin"].get("misfire_fresh") == 0xFF)

    print("== K: four-cylinder engine, unit type unread (counters 5 and 6 never answer) ==")
    k = run(want=0, extras=1, secs=7, unit_id=None, cylinders=4); all_runs.append(k)
    chk("K identification not read (-1), ncyl 0", k["fin"].get("dme") == -1 and k["fin"].get("ncyl") == 0)
    chk("K cylinders 5-8 marked absent (0xF0)", k["fin"].get("cyl_absent") == 0xF0, "cyl_absent=%x" % k["fin"].get("cyl_absent", 0))
    chk("K misfire 4 still read", k["fin"].get("m4") == 4)
    chk("K knock extras need the block: block requested", d(0x4000) in ids_of(k["log"]))
    k2 = run(want=bit(GEAR), extras=0, secs=3); all_runs.append(k2)
    chk("K2 no extras: no misfire counters, no block", not any(d(x) in ids_of(k2["log"]) for x in MIS_DID + [0x4000]))

    print("== L: ambient pressure silent / late / at once (boost against 1013 hPa after 3 s) ==")
    wb = bit(BOOST)
    B1013 = cdiv((2000 - 1013) * 29, 20)                       # 1431 centi-psi
    l1 = run(want=wb, want_tgt=wb, secs=7, baro_after=None, want2=wb, switch_at=2); all_runs.append(l1)
    chk("L1 never answered: no boost at 2 s (before the 3 s wait)", not fresh(l1, BOOST, "pre") and not ((l1["pre"].get("tfresh", 0) >> BOOST) & 1))
    chk("L1 never answered: boost %d and target %d against 1013 hPa" % (B1013, B1013),
        v(l1, BOOST) == B1013 and fresh(l1, BOOST) and t(l1, BOOST) == B1013 and (l1["fin"].get("tfresh", 0) >> BOOST) & 1, "got %d / %d" % (v(l1, BOOST), t(l1, BOOST)))
    chk("L1 ambient NOT published (not fresh, value 0, never seen)", not fresh(l1, AMBIENT) and v(l1, AMBIENT) == 0 and not (l1["fin"].get("seen", 0) >> AMBIENT) & 1)
    chk("L1 peak boost follows the assumed boost", v(l1, PEAK) == B1013)
    # hsfz_core (unchanged) mutes a request that failed twice for 30 s, so a late answer is seen on the next ask after that
    l2 = run(want=wb, want_tgt=wb, secs=36, baro_after=10, want2=wb, switch_at=8); all_runs.append(l2)
    chk("L2 before the answer (8 s): boost %d against 1013, ambient not fresh" % B1013, v(l2, BOOST, "pre") == B1013 and fresh(l2, BOOST, "pre") and not fresh(l2, AMBIENT, "pre"))
    asks = [el for el, e, u in l2["log"] if u[0] == 1 and 0x33 in u[1:]]
    chk("L2 ambient asked again after the assumption (next ask after the 30 s mute of hsfz_core)", any(a > 25.0 for a in asks), "asks at %s" % [round(a, 1) for a in asks])
    chk("L2 after the answer: boost 1450 from the real 1000 hPa, ambient 1000 fresh", v(l2, BOOST) == 1450 and t(l2, BOOST) == 1450 and
        v(l2, AMBIENT) == 1000 and fresh(l2, AMBIENT), "got %d amb %d" % (v(l2, BOOST), v(l2, AMBIENT)))
    l3 = run(want=wb, want_tgt=wb, secs=4); all_runs.append(l3)
    chk("L3 ambient answers at once: boost 1450, min == max == 1450 (never computed against 1013)",
        v(l3, BOOST) == 1450 and l3["fin"].get("lo3") == 1450 and l3["fin"].get("hi3") == 1450 and fresh(l3, AMBIENT))
    l4 = run(want=wb, secs=2, baro_after=None); all_runs.append(l4)
    chk("L4 never answered, 2 s: no boost yet (waits about 3 s)", not fresh(l4, BOOST) and not fresh(l4, AMBIENT))

    print("== P: accelerator pedal (value 28): primary 22 5814, fallback 01 49 after two failures, fast value ==")
    p1 = run(want=bit(PEDAL), secs=6, silent=True); all_runs.append(p1)
    chk("P1 engine unit silent on 22 5814 -> pedal %d from OBD 01 49" % FALLBACK[PEDAL], v(p1, PEDAL) == FALLBACK[PEDAL] and fresh(p1, PEDAL), "got %d" % v(p1, PEDAL))
    p1ids = ids_of(p1["log"])
    chk("P1 requests only 22 5814 and 01 49", p1ids <= {ID, d(0x5814), o(0x49)} and o(0x49) in p1ids, str(sorted(p1ids)))
    n5814 = sum(1 for _, e, u in p1["log"] if u == bytes([0x22, 0x58, 0x14]))
    chk("P1 22 5814 asked exactly twice, then the fallback for this connection", n5814 == 2, "asked %d" % n5814)
    p2 = run(want=bit(PEDAL, RPM), secs=4); all_runs.append(p2)
    np_ = sum(1 for _, e, u in p2["log"] if u[0] == 0x22 and any(((u[k] << 8) | u[k + 1]) == 0x5814 for k in range(1, len(u) - 1, 2)))
    nb = sum(1 for _, e, u in p2["log"] if u == bytes([0x22, 0x40, 0x00]))
    chk("P2 pedal is a fast value: asked every round (as often as the 22 4000 block)", np_ >= 10 and abs(np_ - nb) <= 1, "pedal %d block %d" % (np_, nb))
    chk("P2 pedal %d, rpm %d" % (PRIMARY[PEDAL], PRIMARY[RPM]), v(p2, PEDAL) == PRIMARY[PEDAL] and v(p2, RPM) == PRIMARY[RPM])
    p3 = run(want=bit(PEDAL), secs=3, block_refuse=True, unit_id=bytes([0x0F, 0x99, 0x99])); all_runs.append(p3)
    chk("P3 unknown engine-unit type does not move the pedal to OBD (not a block value)", v(p3, PEDAL) == PRIMARY[PEDAL] and o(0x49) not in ids_of(p3["log"]))
    notw = [r for r in all_runs if not (r is p1 or r is p2 or r is p3) and r is not a and r is not b and r is not cc and r is not dd]
    leak = [r for r in notw if (d(0x5814) in ids_of(r["log"]) or o(0x49) in ids_of(r["log"])) and "pedal" not in r.get("tag", "")]
    chk("pedal (22 5814 / 01 49) never requested in the %d runs that did not want it" % (len(notw) - sum(1 for r in notw if "pedal" in r.get("tag", ""))), not leak)

    print("== all runs: read-only + request size ==")
    svcs = set(u[0] for r in all_runs for _, e, u in r["log"])
    chk("only services 22 and 01 were ever sent (%d requests)" % sum(len(r["log"]) for r in all_runs), svcs <= {0x22, 0x01}, str(sorted(hex(s) for s in svcs)))
    chk("no request longer than 16 bytes", max(len(u) for r in all_runs for _, e, u in r["log"]) <= 16)
    chk("every run connected", all(r["fin"].get("connected") == 1 for r in all_runs))

    fails = [c for c in checks if not c[1]]
    print()
    for name, ok, info in checks:
        print(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not info else "   [" + info + "]"))
    print("\n%d PASS, %d FAIL" % (len(checks) - len(fails), len(fails)))
    print("ALL CHECKS PASSED" if not fails else "%d CHECK(S) FAILED" % len(fails))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
