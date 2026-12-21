#!/usr/bin/env python3
"""Host test of Tuning Owl on the shared reader (package 29, NO CAR).

Reuses the mock gateway of tools/test_owl_read_gateway.py (every source the shared reader uses, request log) and runs
build/src/tuning_test_main.c, which starts owl_read with the masks the plugins compute (tr_want over the page's rows)
and prints tr_fill() of all 31 catalogue entries + the knock-page cells. Asserts:
  - each of the 31 entries: number, target, min / max, validity, scale (primary sources, everything wanted);
  - the default page asks the gateway for the twelve rows' sources only (request log), no knock data without a
    Knock max row; a Knock max row brings the knock data; the knock page (V8 and four-cylinder);
  - reset of min / max through the reset counter; values not on the page are not valid;
  - the DID probe (tuning_debug_report) still runs and lists the sources new to this app, read-only, fits 4096 bytes.
Usage: python3 test_tuning_owl_gateway.py <tuning-test-binary>
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
BIN = sys.argv[1] if len(sys.argv) > 1 else "./tuning-test"
sys.argv = [sys.argv[0], BIN]                      # the mock module reads its binary from argv[1]
import test_owl_read_gateway as M                 # noqa: E402

M.BIN = BIN
O = M                                             # value ids RPM, SPEED, ... and PRIMARY / TARGETS / cdiv
cdiv = M.cdiv


def rnd(v, d):                                     # round half away from zero, literal divisor (tr_scale mode 1)
    q = (abs(v) + d // 2) // d
    return -q if v < 0 else q


def trunc(v, d):
    return cdiv(v, d)


def floor(v, d):
    return v // d


# catalogue entry -> (shared value id, convert raw -> shown, scale, has target)
T = lambda v: trunc(v, 10)
F = lambda v: floor(v, 10)
R10 = lambda v: rnd(v, 10)
I = lambda v: v
CAT = {
    0: (O.BOOST, T, 10, True), 1: (O.IAT, I, 10, False), 2: (O.AFR, I, 100, True), 3: (O.RAIL, I, 10, True),
    4: (O.TIMING, I, 10, True), 5: (O.KR, I, 10, False), 6: (O.TORQUE, I, 10, True), 7: (O.RPM, I, 1, False),
    8: (O.POWER, I, 1, True), 9: (O.COOLANT, I, 10, True), 10: (O.OILP, I, 100, False), 11: (O.OILT, F, 1, False),
    12: (O.BATT, I, 100, False), 15: (O.TRANS, I, 10, False),
    16: (O.SPEED, I, 1, False), 17: (O.GEAR, I, 1, False), 18: (O.MAF, R10, 1, False), 19: (O.THROTTLE, R10, 1, False),
    20: (O.LOAD, R10, 1, False), 21: (O.AMBIENT, I, 1, False), 22: (O.LAMBDA, R10, 100, True), 23: (O.STFT, I, 10, False),
    24: (O.LTFT, I, 10, False), 25: (O.ACCL, R10, 100, False), 26: (O.ACCQ, R10, 100, False), 27: (O.CAMIN, R10, 10, False),
    28: (O.CAMEX, R10, 10, False), 29: (O.PEAK, T, 10, False),
    30: (O.PEDAL, R10, 1, False),                  # 2026-12-21: accelerator pedal, deci-% shown in whole %
}
NAMES = {0: "Boost", 1: "Intake temp", 2: "AFR", 3: "Rail", 4: "Timing", 5: "Knock retard", 6: "Torque", 7: "RPM",
         8: "HP est", 9: "Coolant", 10: "Oil press", 11: "Oil temp", 12: "Battery", 13: "Knock max", 14: "(empty)",
         15: "Trans temp", 16: "Road speed", 17: "Gear", 18: "Air mass", 19: "Throttle", 20: "Engine load",
         21: "Ambient", 22: "Lambda", 23: "Fuel trim short", 24: "Fuel trim long", 25: "Accel forward",
         26: "Accel sideways", 27: "Intake cam", 28: "Exhaust cam", 29: "Peak boost", 30: "Pedal"}


def run(rows, **kw):
    os.environ["TUNING_ROWS"] = rows
    os.environ.pop("TUNING_PROBE", None)
    return M.run(**kw)


def main():
    checks = []

    def chk(name, ok, info=""):
        checks.append((name, bool(ok), info))

    def g(r, key, tag="fin"):
        return r[tag].get(key, -999999)

    runs = []
    print("== A: every catalogue entry on the page (all 29 values + knock), engine unit answers all ==")
    a = run("all", secs=6); runs.append(a)
    chk("A masks: all 29 values, the 8 targets, knock extras", g(a, "want") == M.ALL and g(a, "wtgt") == M.TGT and g(a, "ext") == 1,
        "want=%x wtgt=%x ext=%d" % (g(a, "want"), g(a, "wtgt"), g(a, "ext")))
    for i, (vid, conv, sc, tg) in sorted(CAT.items()):
        exp = conv(M.PRIMARY[vid])
        ok = g(a, "s%d" % i) == 1 and g(a, "ao%d" % i) == 1 and g(a, "a%d" % i) == exp and g(a, "sc%d" % i) == sc
        info = "act %d/%d ok %d sc %d" % (g(a, "a%d" % i), exp, g(a, "ao%d" % i), g(a, "sc%d" % i))
        if tg:
            texp = conv(M.TARGETS[vid])
            ok = ok and g(a, "h%d" % i) == 1 and g(a, "to%d" % i) == 1 and g(a, "t%d" % i) == texp
            info += " tgt %d/%d" % (g(a, "t%d" % i), texp)
        else:
            ok = ok and g(a, "h%d" % i) == 0
        if vid == O.PEAK:
            ok = ok and g(a, "se%d" % i) == 0
        else:
            ok = ok and g(a, "se%d" % i) == 1 and g(a, "lo%d" % i) == exp and g(a, "hi%d" % i) == exp
            info += " lo %d hi %d" % (g(a, "lo%d" % i), g(a, "hi%d" % i))
        chk("A row %2d %-16s = %s (scale %d)%s" % (i, NAMES[i], exp, sc, " target %s" % conv(M.TARGETS[vid]) if tg else ""), ok, info)
    chk("A row 13 Knock max = 0.300 (worst of 50..300), range 0.050 .. 0.300",
        g(a, "ao13") == 1 and g(a, "a13") == 300 and g(a, "sc13") == 1000 and g(a, "se13") == 1 and g(a, "lo13") == 50 and g(a, "hi13") == 300)
    chk("A row 14 (empty) hidden", g(a, "s14") == 0)
    chk("A knock cells 1-6 = 50..300, misfires 1..6, 7 + 8 absent",
        [g(a, "kc%d" % n) for n in range(1, 9)] == [50, 100, 150, 200, 250, 300, -2, -2] and
        [g(a, "mc%d" % n) for n in range(1, 9)] == [1, 2, 3, 4, 5, 6, -2, -2])

    print("== B: the default page (twelve default rows) ==")
    b = run("0,1,2,3,4,5,6,7,8,9,10,11", secs=5); runs.append(b)
    want_b = M.bit(O.BOOST, O.IAT, O.AFR, O.RAIL, O.TIMING, O.KR, O.TORQUE, O.RPM, O.POWER, O.COOLANT, O.OILP, O.OILT)
    tgt_b = M.bit(O.BOOST, O.AFR, O.RAIL, O.TIMING, O.TORQUE, O.POWER, O.COOLANT)
    chk("B masks: the twelve values, seven targets, no extras", g(b, "want") == want_b and g(b, "wtgt") == tgt_b and g(b, "ext") == 0)
    for i in range(12):
        vid, conv, sc, tg = CAT[i]
        chk("B row %2d %-12s valid, = %d" % (i, NAMES[i], conv(M.PRIMARY[vid])), g(b, "ao%d" % i) == 1 and g(b, "a%d" % i) == conv(M.PRIMARY[vid]))
    chk("B rows not on the page are not valid (gear, speed, lambda, battery, Knock max, pedal)",
        all(g(b, "ao%d" % i) == 0 for i in (17, 16, 22, 12, 13, 30)))
    got = M.ids_of(b["log"])
    allowed = {M.ID, M.d(0x4000), M.d(0x4205), M.d(0x4AB0), M.d(0x5640), M.d(0x4704), M.d(0x5658), M.d(0x56C1), M.d(0x59FD),
               M.d(0x554A), M.d(0x5717), M.d(0x4310), M.d(0x5822), M.d(0x586F), M.o(0x33)}
    chk("B requests only the twelve rows' sources (+ ambient for boost, block for rpm / intake / timing / torque target)",
        got <= allowed and got >= allowed - {M.ID}, str(sorted(got ^ allowed)))
    chk("B no knock data without a Knock max row (no misfire counters)", not any(M.d(x) in got for x in M.MIS_DID))

    print("== C: a Knock max row on the page brings the knock data ==")
    c = run("13,7", secs=5); runs.append(c)
    chk("C masks: rpm + knock extras", g(c, "want") == M.bit(O.RPM) and g(c, "ext") == 1)
    chk("C Knock max 0.300, misfire counters asked", g(c, "a13") == 300 and g(c, "ao13") == 1 and any(M.d(x) in M.ids_of(c["log"]) for x in M.MIS_DID))

    print("== D: knock page of a V8 (no rows, knock extras only) ==")
    d = run("", extras=1, secs=6, unit_id=bytes([0x0F, 0x24, 0x60]), cylinders=8); runs.append(d)
    chk("D eight cylinders, knock 1-4 first unit, 5-8 second unit",
        g(d, "ncyl") == 8 and [g(d, "kc%d" % n) for n in range(1, 9)] == [50, 100, 150, 200, 350, 400, 450, 500])
    chk("D misfires 1-8", [g(d, "mc%d" % n) for n in range(1, 9)] == list(range(1, 9)))
    chk("D knock page reads no row value", g(d, "want") == 0 and all(g(d, "ao%d" % i) == 0 for i in CAT))

    print("== E: knock page of a four-cylinder engine (counters 5 and 6 never answer) ==")
    e = run("", extras=1, secs=7, unit_id=None, cylinders=4); runs.append(e)
    chk("E cylinders 5-8 absent (-2), 1-4 with values", [g(e, "kc%d" % n) for n in range(5, 9)] == [-2] * 4 and
        [g(e, "kc%d" % n) for n in range(1, 5)] == [50, 100, 150, 200] and g(e, "mc4") == 4)

    print("== F: reset of min / max ==")
    f = run("0,29,7", secs=5, reset_at=3, boost_ramp=True); runs.append(f)
    chk("F before reset: boost max 14.5, peak 14.5", g(f, "hi0", "pre") == 145 and g(f, "a29", "pre") in (145, 72) and g(f, "lo0", "pre") in (72, 145))
    chk("F after reset: boost now 7.2, min == max == 7.2, peak 7.2", g(f, "a0") == 72 and g(f, "lo0") == 72 and g(f, "hi0") == 72 and g(f, "a29") == 72,
        "a0 %d lo %d hi %d peak %d" % (g(f, "a0"), g(f, "lo0"), g(f, "hi0"), g(f, "a29")))

    print("== G: engine unit silent on single values -> fallbacks still fill the rows ==")
    s = run("2,3,11,10,18,22", secs=12, silent=True); runs.append(s)
    chk("G AFR %d from OBD" % M.FALLBACK[O.AFR], g(s, "a2") == M.FALLBACK[O.AFR] and g(s, "ao2") == 1)
    chk("G rail %d from OBD, target still from the engine unit" % M.FALLBACK[O.RAIL], g(s, "a3") == M.FALLBACK[O.RAIL] and g(s, "t3") == 220)
    chk("G oil temp %d C from 22 4402" % floor(M.FALLBACK[O.OILT], 10), g(s, "a11") == floor(M.FALLBACK[O.OILT], 10) and g(s, "ao11") == 1)
    chk("G oil pressure from 22 4436", g(s, "a10") == M.FALLBACK[O.OILP] and g(s, "ao10") == 1)
    chk("G air mass from OBD (180 kg/h)", g(s, "a18") == rnd(M.FALLBACK[O.MAF], 10) and g(s, "ao18") == 1)
    chk("G lambda from OBD (0.95)", g(s, "a22") == rnd(M.FALLBACK[O.LAMBDA], 10) and g(s, "ao22") == 1)

    print("== P: DID probe (one-shot, read-only) ==")
    os.environ["TUNING_PROBE"] = "1"; os.environ["TUNING_ROWS"] = ""
    p = M.run(secs=1); os.environ.pop("TUNING_PROBE", None)
    rep = p["raw"]
    print(rep)
    lines = {ln.split()[0]: ln for ln in rep.splitlines() if ln.strip()}
    for lab, src in (("gear-564F", "22 564F"), ("maf-4ABC", "22 4ABC"), ("acc-long", "22 5532"), ("acc-lat", "22 4812"),
                     ("speed-obd", "01 0D"), ("load-obd", "01 04"), ("stft-obd", "01 06"), ("ltft-obd", "01 07"),
                     ("maf-obd", "01 10"), ("tps-obd", "01 11"), ("iat-obd", "01 0F"), ("cool-obd", "01 05"),
                     ("tim-obd", "01 0E"), ("rail-obd", "01 23"), ("lam-obd", "01 34")):
        ln = lines.get(lab, "")
        chk("P probe line %-9s %s answered" % (lab, src), src in ln and " OK" in ln, ln)
    chk("P probe report complete within the apps' 4096-byte buffer", "Read-only probe." in rep and len(rep.encode()) < 4096 + 40, "%d bytes" % len(rep))
    chk("P probe still lists the old channels (boost-t, retard, trans-egs, misf-1, baro)", all(k in lines for k in ("boost-t", "retard", "trans-egs", "misf-1", "baro")))
    runs.append(p)

    print("== all runs: read-only + request size ==")
    svcs = set(u[0] for r in runs for _, e, u in r["log"])
    chk("only services 22 and 01 were ever sent (%d requests)" % sum(len(r["log"]) for r in runs), svcs <= {0x22, 0x01}, str(sorted(hex(x) for x in svcs)))
    chk("no request longer than 16 bytes", max(len(u) for r in runs for _, e, u in r["log"]) <= 16)
    chk("every run connected", all(r["fin"].get("connected") == 1 for r in runs if r is not p))

    fails = [x for x in checks if not x[1]]
    print()
    for name, ok, info in checks:
        print(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not info else "   [" + info + "]"))
    print("\n%d PASS, %d FAIL" % (len(checks) - len(fails), len(fails)))
    print("ALL CHECKS PASSED" if not fails else "%d CHECK(S) FAILED" % len(fails))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
