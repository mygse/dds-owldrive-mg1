#!/usr/bin/env python3
"""Dropout test for the live readers (package 33, NO CAR).

User report 2026-12-27, Track Owl at a red light: engine speed, coolant, intake and power blank while speed, boost and
oil stay; gearbox temperature mostly missing.

The mock plays the LINK PROGRAM (diagbridge), not a bare gateway: it takes one request at a time, needs a fixed time for
each, and turns a request the car does not answer into `7F <sid> 25` after 2 s (as REQ_WAIT_MS there). The drivers print
the 'fresh' bits every 100 ms; the checks measure for how long each value was blank.

Usage: python3 test_owl_dropout_gateway.py <owl-read-test> <trackdeck-test> [--measure]
       --measure prints the blank times only (used on the old sources to show the fault).
"""
import os, re, socket, struct, subprocess, sys, threading, time

OWL, TD = sys.argv[1], sys.argv[2]
MEASURE = "--measure" in sys.argv
ONLY10 = "--only10" in sys.argv                            # quick run: the outage checks alone

RPM, SPEED, BOOST, PEAK, IAT, AFR, TORQUE, POWER, COOLANT, OILT, OILP, TRANS = 0, 1, 3, 4, 5, 10, 17, 18, 19, 20, 21, 22
PAGE = {"RPM": RPM, "SPEED": SPEED, "BOOST": BOOST, "OILT": OILT, "OILP": OILP, "COOLANT": COOLANT, "TRANS": TRANS,
        "POWER": POWER, "IAT": IAT}                       # the page of the user's photo
STRICT = 2                                                # OWL_X_STRICT


def be16(v):
    return bytes([(v >> 8) & 0xFF, v & 0xFF])


def block(rpm=1600):
    b = bytearray(63)
    b[6:8] = be16(rpm); b[14] = 100; b[15:17] = be16(3631); b[17:19] = be16(150); b[25:27] = be16(700)
    return bytes(b)


BASE = {0xF150: bytes([0x0F, 0x26, 0xB4]), 0x4000: block(), 0x4205: be16(12800), 0x5717: be16(500), 0x5822: bytes([165]),
        0x586F: be16(1200), 0x5640: be16(4096), 0x4150: bytes(23)}     # 4150 all zero = the car's reply of 2026-12-25
OBD = {0x0C: be16(3200), 0x0D: bytes([0]), 0x0F: bytes([70]), 0x33: bytes([100]), 0x05: bytes([130]), 0x0E: bytes([150]),
       0x34: bytes([0x80, 0, 0, 0]), 0x23: be16(500), 0x04: bytes([40]), 0x11: bytes([30]), 0x10: be16(400), 0x06: bytes([128]), 0x07: bytes([128])}


class Car:
    """latency: seconds per request; quiet: list of (from, to, predicate(ecu, ids) or None, 'silent' or 'busy');
    egs: {id: data}; dme: overrides of BASE (None = refused with NRC 31)"""

    def __init__(self, latency=0.06, quiet=(), egs=None, dme=None, dme_at=()):
        self.lat, self.quiet, self.egs, self.dme, self.dme_at, self.log = latency, quiet, egs or {}, {**BASE, **(dme or {})}, dme_at, []

    def answer(self, ecu, uds, el):
        sid = uds[0]
        ids = [(uds[k] << 8) | uds[k + 1] for k in range(1, len(uds) - 1, 2)] if sid == 0x22 else list(uds[1:])
        for a, b, pred, how in self.quiet:
            if a <= el < b and (pred is None or pred(ecu, ids)):
                if how == "busy":
                    time.sleep(self.lat); return bytes([0x7F, sid, 0x21])
                time.sleep(2.0); return bytes([0x7F, sid, 0x25])
        time.sleep(self.lat)
        src = dict(self.dme)
        for t, over in self.dme_at:
            if el >= t:
                src.update(over)
        data = {0x12: src if sid == 0x22 else OBD, 0x18: self.egs}.get(ecu, {})
        vals = [data.get(i) for i in ids]
        if any(v is None for v in vals):
            return bytes([0x7F, sid, 0x31 if sid == 0x22 else 0x12])
        idb = (lambda i: be16(i)) if sid == 0x22 else (lambda i: bytes([i]))
        return bytes([sid + 0x40]) + b"".join(idb(i) + v for i, v in zip(ids, vals))

    def serve(self, srv):
        t0 = [None]

        def one(conn):
            with conn:
                def exact(n):
                    o = b""
                    while len(o) < n:
                        d = conn.recv(n - len(o))
                        if not d:
                            raise EOFError
                        o += d
                    return o
                while True:
                    ln, _ = struct.unpack(">IH", exact(6)); req = exact(ln); ecu, uds = req[1], bytes(req[2:])
                    if t0[0] is None:
                        t0[0] = time.monotonic()
                    el = time.monotonic() - t0[0]; self.log.append((el, ecu, uds))
                    rep = self.answer(ecu, uds, el); body = bytes([ecu, 0xF4]) + rep
                    conn.sendall(struct.pack(">IH", len(body), 1) + body)

        while True:
            try:
                c, _ = srv.accept()
            except OSError:
                return
            try:
                one(c)
            except Exception:
                pass


def run(car, secs, want=None, extras=0, td=False):
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(4)
    threading.Thread(target=car.serve, args=(srv,), daemon=True).start()
    env = dict(os.environ, HSFZ_BRIDGE_PORT=str(srv.getsockname()[1]))
    a = [TD if td else OWL, "--host", "169.254.1.1", "--port", "6801", "--secs", str(secs), "--trace"]
    if not td:
        w = 0
        for i in (want or PAGE.values()):
            w |= 1 << i
        a += ["--want", hex(w | 1 << PEAK), "--extras", str(extras)]
    r = subprocess.run(a, capture_output=True, text=True, timeout=secs + 40, env=env)
    srv.close()
    return [{k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", l)} for l in r.stdout.splitlines() if l.startswith("trace")]


def blank(tr, i, after=0.0):
    """longest blank stretch (seconds) of value i after its first appearance (never seen: the whole run)"""
    seen = False; cur = best = 0
    for s in tr:
        if s["ms"] < after * 1000:
            continue
        ok = s["connected"] and (s["fresh"] >> i) & 1
        if ok:
            seen = True; cur = 0
        elif seen:
            cur += 1; best = max(best, cur)
    return best / 10.0 if seen else 999.0


def first(tr, i):
    return next((s["ms"] / 1000.0 for s in tr if s["connected"] and (s["fresh"] >> i) & 1), 999.0)


CHECKS = []


def chk(name, ok, info=""):
    CHECKS.append((name, bool(ok), info))


def show(title, tr, names):
    print("== %s ==" % title)
    print("   blank seconds: " + "  ".join("%s %.1f" % (n, blank(tr, i)) for n, i in names.items()))


HERE = os.path.dirname(os.path.abspath(__file__))
HDR = [p for p in (os.path.join(HERE, "..", "build", "src"), os.path.join(HERE, "..", "..", "src")) if os.path.isfile(os.path.join(p, "trackdeck_data.h"))][0]
_e = re.search(r"enum \{ (TD_BOOST.*?TD_N) \};", open(os.path.join(HDR, "trackdeck_data.h"), encoding="utf-8").read(), re.S).group(1)
TDI = {n.strip(): k for k, n in enumerate(re.sub(r"/\*.*?\*/", "", _e, flags=re.S).split(","))}      # value numbers of trackdeck_data.h

EGS_NONE = {}                                  # the car on 2026-12-25: D9D0 refused; DA12 not known there
EGS_DA12 = {0xDA12: be16(48 + 83)}             # 83 C
DME4650 = {0x4650: bytes([172])}               # 172 * 0.75 - 48 = 81 C
is4000 = lambda ecu, ids: ecu == 0x12 and 0x4000 in ids


def part_menu(pg):
    # ---- 1: the link gives nothing for 4 s (no answer from any unit), then all is well
    t = run(Car(quiet=[(6, 10, None, "silent")], egs=EGS_DA12), 45)
    show("1 nothing answers for 4 s, 60 ms link", t, pg)
    for n, i in pg.items():
        chk("1 %s blank at most 1 s" % n, blank(t, i) <= 1.0, "%.1f s" % blank(t, i))
    # ---- 2: the link answers 'busy' for 2 s
    t = run(Car(quiet=[(6, 8, None, "busy")], egs=EGS_DA12), 45)
    show("2 'busy' for 2 s, 60 ms link", t, pg)
    chk("2 no value blanks", all(blank(t, i) == 0 for i in pg.values()), str({n: blank(t, i) for n, i in pg.items()}))
    # ---- 3: one lost 22 4000, slow link
    n4000 = [0]

    def once(ecu, ids):
        if is4000(ecu, ids):
            n4000[0] += 1
            return n4000[0] == 1
        return False
    t = run(Car(latency=1.0, quiet=[(18, 999, once, "silent")], egs=EGS_DA12), 60)
    show("3 one lost 22 4000, 1 s per request", t, pg)
    chk("3 no value blanks", all(blank(t, i) == 0 for i in pg.values()), str({n: blank(t, i) for n, i in pg.items()}))
    # ---- 4: 22 4000 unanswered for 20 s (hypothetical engine-stopped behaviour), the rest answers
    c = Car(quiet=[(6, 26, is4000, "silent")], egs=EGS_DA12); t = run(c, 50)
    show("4 only 22 4000 silent for 20 s", t, pg)
    chk("4 no value blanks (standard OBD values take over)", all(blank(t, i) == 0 for i in pg.values()), str({n: blank(t, i) for n, i in pg.items()}))
    chk("4 the 22 4000 block is used again afterwards", any(el > 40 and u == b"\x22\x40\x00" for el, e, u in c.log))
    chk("4 while silent it is asked at most 4 times", sum(1 for el, e, u in c.log if 6 <= el < 26 and u == b"\x22\x40\x00") <= 4)
    # ---- 5: refused 22 4000 for 20 s (negative answer while the engine stands)
    c = Car(dme_at=[(6, {0x4000: None}), (26, {0x4000: block()})], egs=EGS_DA12); t = run(c, 45)
    show("5 only 22 4000 refused for 20 s", t, pg)
    chk("5 no value blanks", all(blank(t, i) == 0 for i in pg.values()), str({n: blank(t, i) for n, i in pg.items()}))
    # ---- 6: FFFF = not available (AFR, as in the car log); engine speed FFFF in the block
    t = run(Car(dme_at=[(5, {0x5640: b"\xff\xff"})], egs=EGS_DA12), 20, want=[RPM, AFR, OILT, BOOST])
    show("6 AFR answers FFFF from 5 s on", t, {"RPM": RPM, "AFR": AFR, "OILT": OILT, "BOOST": BOOST})
    chk("6 FFFF is never shown as a number", all(s["afr"] < 3000 for s in t), "max %d" % max(s["afr"] for s in t))
    chk("6 AFR ends as not available, the others stay", not (t[-1]["fresh"] >> AFR) & 1 and all(blank(t, i) == 0 for i in (RPM, OILT, BOOST)))
    # ---- 7: one identifier refused for good must not slow the others: requests per round
    c = Car(dme={0x586F: None, 0x4436: None}, egs=EGS_DA12); t = run(c, 20)
    n4205 = [u for el, e, u in c.log if el > 10 and len(u) == 3 and u[1:3] == b"\x42\x05"]
    show("7 oil pressure refused for good", t, {k: v for k, v in pg.items() if k != "OILP"})
    chk("7 the other values stay in one group (no single 22 4205 after 10 s)", len(n4205) == 0, "%d single reads" % len(n4205))
    # ---- 8: gearbox temperature sources
    for name, egs, dme, exp in (("gearbox unit DA12", EGS_DA12, {}, 830), ("gearbox unit D9D0 (newer unit)", {0xD9D0: bytes([130])}, {}, 900),
                                ("engine unit 4650", EGS_NONE, DME4650, 810),
                                ("engine unit 4150 (manual)", EGS_NONE, {0x4150: bytes(20) + be16(3481) + b"\0"}, 750)):
        c = Car(egs=egs, dme=dme); t = run(c, 14)
        chk("8 %s = %.1f C within 3 s, no gap" % (name, exp / 10.0), t[-1]["trans"] == exp and first(t, TRANS) <= 3.0 and blank(t, TRANS) == 0,
            "%s first %.1f blank %.1f" % (t[-1]["trans"], first(t, TRANS), blank(t, TRANS)))
        bad = [u.hex() for el, e, u in c.log if el > 6 and ((e == 0x18 and int.from_bytes(u[1:3], "big") not in egs) or (e == 0x12 and u in (b"\x22\x41\x50", b"\x22\x46\x50") and (egs or (u == b"\x22\x41\x50") == (0x4650 in dme))))]
        chk("8 %s: refused sources left alone after 6 s" % name, not bad, str(bad[:4]))
    c = Car(egs=EGS_NONE); t = run(c, 20)
    chk("8 no source at all: gearbox temp blank, never a made-up number", first(t, TRANS) == 999.0)
    chk("8 no source at all: the rest runs, sources asked rarely", all(blank(t, i) == 0 for n, i in pg.items() if n != "TRANS") and
        sum(1 for el, e, u in c.log if e == 0x18) <= 4, "%d requests to the gearbox unit" % sum(1 for el, e, u in c.log if e == 0x18))
    c = Car(egs=EGS_DA12, quiet=[(0, 999, lambda e, ids: e == 0x18, "silent")], dme=DME4650); t = run(c, 40)
    show("8b gearbox unit silent, engine unit 4650", t, pg)
    chk("8b silent gearbox unit: value from the engine unit, others not blanked", t[-1]["trans"] == 810 and all(blank(t, i) == 0 for i in pg.values()))
    chk("8b silent gearbox unit asked at most 3 times in 40 s", sum(1 for el, e, u in c.log if e == 0x18) <= 3, str(sum(1 for el, e, u in c.log if e == 0x18)))
    # ---- 9: 1 s per request, nothing wrong
    t = run(Car(latency=1.0, egs=EGS_DA12), 60)
    show("9 1 s per request, nothing wrong", t, pg)
    chk("9 no value blanks", all(blank(t, i) == 0 for i in pg.values()), str({n: blank(t, i) for n, i in pg.items()}))


def part_outage():
    # ---- 10: Dyno Owl keeps the strict 3 s rule
    t = run(Car(quiet=[(6, 14, None, "silent")], egs=EGS_DA12), 20, want=[RPM, SPEED], extras=STRICT)
    gone = min([s["ms"] for s in t if s["ms"] > 6000 and not (s["fresh"] >> RPM) & 1] or [99999])
    chk("10 strict rule (Dyno Owl): no held engine speed for a recording", gone <= 13500, "blank from %d ms" % gone)
    t = run(Car(quiet=[(6, 60, None, "silent")], egs=EGS_DA12), 30)
    chk("10 the connection is kept while the link still answers (first 18 s of the outage)", all(s["connected"] for s in t if 1000 < s["ms"] < 24000))
    gone = min([s["ms"] for s in t if s["ms"] > 6000 and not (s["fresh"] >> RPM) & 1] or [99999])
    chk("10 a lasting outage does blank the engine speed (hold time plus the round in progress, not for ever)", 12000 <= gone <= 22500, "blank from %d ms" % gone)


def part_fs():
    # ---- Track Owl full screen (trackdeck_data.c, own reader)
    tn = {k: v for k, v in TDI.items() if k in ("TD_BOOST", "TD_AFR", "TD_COOL", "TD_TRANS", "TD_IAT", "TD_OILP", "TD_OILT", "TD_RPM", "TD_SPEED", "TD_LOAD")}
    for title, car, secs in (("T1 FS: nothing answers for 4 s", Car(quiet=[(8, 12, None, "silent")], egs=EGS_DA12), 45),
                             ("T2 FS: 'busy' for 2 s", Car(quiet=[(8, 10, None, "busy")], egs=EGS_DA12), 45),
                             ("T3 FS: 1 s per request", Car(latency=1.0, egs=EGS_DA12), 90),
                             ("T4 FS: gearbox unit refuses, engine unit 4650", Car(dme=DME4650), 25)):
        t = run(car, secs, td=True); show(title, t, tn)
        lim = 1.0 if title.startswith("T1") else 0.0
        worst = {n: blank(t, i, 45.0 if title.startswith("T3") else 0.0) for n, i in tn.items()}
        chk("%s: blank at most %.0f s" % (title, lim), max(worst.values()) <= lim, str(worst))
        if title.startswith("T4"):
            chk("T4 FS: 81.0 C", t[-1]["trans"] == 810, str(t[-1]["trans"]))
            chk("T4 FS: refused sources left alone", not any(el > 8 and (e == 0x18 or u == b"\x22\x41\x50") for el, e, u in car.log))


def main():
    pg = PAGE
    if not ONLY10:
        part_menu(pg)
    if not MEASURE:
        part_outage()
    if not ONLY10:
        part_fs()
    if MEASURE:
        return
    bad = [c for c in CHECKS if not c[1]]
    print()
    for n, ok, info in CHECKS:
        print(("PASS  " if ok else "FAIL  ") + n + ("" if ok or not info else "   [" + info + "]"))
    print("\n%d PASS, %d FAIL" % (len(CHECKS) - len(bad), len(bad)))
    print("ALL CHECKS PASSED" if not bad else "%d CHECK(S) FAILED" % len(bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
