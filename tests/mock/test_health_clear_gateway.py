#!/usr/bin/env python3
"""End-to-end test of clearing fault memories (package 34, NO CAR): the real data layer (build/src/health_e2e_main.c) against a
simulated car, directly (as over a cable) and through the real link program (host build of diagbridge, fake DSI in proxy mode).
The simulated car writes down every request it receives, so "refused before sending" means: it never arrived here.
Usage: test_health_clear_gateway.py <health-e2e> <diagbridge-host> <diagbridge-host of package 33>"""
import os, re, signal, socket, struct, subprocess, sys, threading, time

E2E, BRIDGE, OLD = sys.argv[1:4]
fails = checks = 0
PORTS = iter(range(43100, 43400))


def check(name, ok, extra=""):
    global fails, checks
    checks += 1
    fails += 0 if ok else 1
    if not ok or "-v" in sys.argv:
        print("  %s %s %s" % ("ok  " if ok else "FAIL", name, extra if not ok else ""))


class Car:
    """units: address -> number of faults. beh: address -> ("ok"|"back", n) | ("nrc", x) | ("silent",) | ("busy", n) | ("pend", seconds, "ok"|"silent")"""
    def __init__(self, units, beh=None, lat=0.0, speed=0, gear=0, move_after=None, park_after=None, form6=False):
        self.f = dict(units); self.beh = beh or {}; self.lat = lat; self.speed = speed; self.gear = gear; self.form6 = form6
        self.move_after, self.park_after = move_after, park_after
        self.log, self.asked, self.on_clear = [], {}, None
        self.srv = socket.socket(); self.srv.bind(("127.0.0.1", 0)); self.srv.listen(8)
        self.port = self.srv.getsockname()[1]
        threading.Thread(target=self.accept, daemon=True).start()

    def accept(self):
        while True:
            try: c, _ = self.srv.accept()
            except OSError: return
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            threading.Thread(target=self.serve, args=(c,), daemon=True).start()

    def serve(self, c):
        def exact(n):
            o = b""
            while len(o) < n:
                d = c.recv(n - len(o))
                if not d: raise EOFError
                o += d
            return o
        try:
            while True:
                ln, ctrl = struct.unpack(">IH", exact(6)); b = exact(ln)
                if ctrl != 1:
                    self.log.append((time.time(), -1, struct.pack(">H", ctrl) + b)); continue
                ecu, u = b[1], b[2:]
                self.log.append((time.time(), ecu, u))
                for wait, r in self.answer(ecu, u):
                    time.sleep(wait)
                    if r is not None: c.sendall(struct.pack(">IH", len(r) + 2, 1) + bytes([ecu, 0xF4]) + r)
        except (EOFError, OSError):
            pass

    def answer(self, ecu, u):
        L = self.lat
        if ecu == 0x12 and u == b"\x01\x0d": return [(L, bytes([0x41, 0x0D, self.speed]))]
        if ecu == 0x18 and u == b"\x22\xda\x2e": return [(L, bytes([0x62, 0xDA, 0x2E, self.gear, 6 if self.form6 and not self.gear else self.gear]))]
        if ecu == 0x12 and u == b"\x22\x55\x42": return [(L, bytes([0x62, 0x55, 0x42, 4 if not self.gear else 5]))]
        if u[:2] == b"\x19\x02":
            n = self.f.get(ecu)
            if n is None: return [(L, bytes([0x7F, 0x19, 0x25]))] if L < 1 else [(L, bytes([0x7F, 0x19, 0x25]))]
            return [(L, b"\x59\x02\xff" + b"".join(bytes([ecu, 0x10 + i, 0x20, 0x2F]) for i in range(n)))]
        if u[:1] == b"\x14":
            k = self.asked[ecu] = self.asked.get(ecu, 0) + 1
            total = sum(self.asked.values())
            if self.move_after and total >= self.move_after: self.speed = 6
            if self.park_after and total >= self.park_after: self.gear = 3
            if self.on_clear: self.on_clear(total)
            b = self.beh.get(ecu, ("ok",))
            if b[0] == "nrc": return [(L, bytes([0x7F, 0x14, b[1]]))]
            if b[0] == "silent": return []
            if b[0] == "busy" and k <= b[1]: return [(L, bytes([0x7F, 0x14, 0x21]))]
            if b[0] == "pend" and b[2] == "silent": return [(L, bytes([0x7F, 0x14, 0x78]))]
            self.f[ecu] = b[1] if b[0] == "back" else 0
            if b[0] == "pend": return [(L, bytes([0x7F, 0x14, 0x78])), (b[1], b"\x54")]
            return [(L, b"\x54")]
        if u[:1] == b"\x31": return [(L, bytes([0x71]) + u[1:4])]
        return [(L, bytes([0x7F, u[0], 0x31]))]

    def clears(self): return [(e, u.hex().upper()) for _, e, u in self.log if u[:1] == b"\x14"]

    def unsafe(self):
        """clears without a complete, fresh standstill check directly before them"""
        bad, sp, pk, p0 = 0, 0, 0, 0
        for t, e, u in self.log:
            if e == 0x12 and u == b"\x01\x0d": sp = t
            elif e == 0x18 and u == b"\x22\xda\x2e": pk = t if self.form6 else 0; p0 = t
            elif e == 0x12 and u == b"\x22\x55\x42": pk = p0
            elif u[:1] == b"\x14":
                if not (sp and pk and t - sp < 5.5 and t - pk < 5.5): bad += 1
                sp = pk = 0
        return bad

    def close(self): self.srv.close()


def run(car, args, bridge=None, timeout=200, env_extra=None):
    env = dict(os.environ, HSFZ_BRIDGE_PATH="/nonexistent", OWLPAUSE_RAM="/tmp/healthe2e/none")
    os.makedirs("/tmp/healthe2e", exist_ok=True)
    if os.path.exists("/tmp/healthe2e/units.prefs"): os.remove("/tmp/healthe2e/units.prefs")
    bp = next(PORTS)
    if bridge:
        env.update(HSFZ_BRIDGE_PATH=bridge, HSFZ_BRIDGE_PORT=str(bp), DIAGBRIDGE_FAKE="proxy:%d" % car.port)
        host = ["127.0.0.2", "6801"]
    else:
        host = ["127.0.0.1", str(car.port)]
    env.update(env_extra or {})
    open("/tmp/diagbridge.log", "w").close()
    r = subprocess.run([E2E] + host + args, capture_output=True, text=True, timeout=timeout, env=env)
    car.blog = open("/tmp/diagbridge.log", errors="replace").read()
    subprocess.run(["pkill", "-f", "--", "--port %d" % bp])
    time.sleep(0.15)
    if r.stderr and "ERROR" in r.stderr: print(r.stderr[-1500:])
    return r.stdout


def units(out): return {int(m.group(1), 16): dict(res=int(m.group(2)), nrc=int(m.group(3), 16), before=int(m.group(4)), after=int(m.group(5)), v=int(m.group(6)))
                        for m in re.finditer(r"unit (\w\w) res=(\d+) nrc=(\w\w) before=(-?\d+) after=(-?\d+) verdict=(\d+)", out)}


def end(out): m = re.search(r"end=(\d+) rescanned=(\d) scanned=(\d+)/(\d+) ms=(\d+)", out); return tuple(int(x) for x in m.groups()) if m else (None,) * 5


DONE, STOP, MOVING, NOTPARK, UNREAD, BUSY, LOST, OLDLINK = 1, 2, 3, 4, 5, 6, 7, 8
FIVE = {0x12: 3, 0x18: 0, 0x29: 5, 0x40: 2, 0x01: 1, 0x60: 0, 0x10: 4}
for name, br in (("directly (cable)", None), ("through the link program", BRIDGE)):
    print(name)
    c = Car(FIVE); o = run(c, ["run", "all"], br); u = units(o); e = end(o)
    check("all units accept", e[0] == DONE and e[1] == 1 and len(u) == 5 and all(x["v"] == 0 for x in u.values()), o)
    check("clean units get no clear, everything else exactly one, exactly 14 FF FF FF", sorted(c.clears()) == sorted((a, "14FFFFFF") for a, n in FIVE.items() if n), c.clears())
    check("every clear has its own fresh check", c.unsafe() == 0)
    check("nothing else than reads and clears arrives at the car", all(x[2][0] in (0x01, 0x02, 0x09, 0x19, 0x22, 0x14) for x in c.log), {x[2][:1].hex() for x in c.log})
    check("the new scan asks every unit of the car once", e[2] == e[3] == 7)
    if br:
        check("log: every clear, start and end of the run", c.blog.count("CLEAR ecu") == 5 and "clear run, 5 units" in c.blog and "ended (all units done): 5 accepted, 0 refused, 0 no answer, 0 not sent" in c.blog, c.blog[-900:])
        check("log: no VIN", "WBA" not in c.blog)
    else:
        check("our own words never go to the car's gateway", not any(x[1] == -1 for x in c.log), [x for x in c.log if x[1] == -1])
    c.close()
    beh = {0x29: ("back", 2), 0x40: ("nrc", 0x22), 0x01: ("silent",), 0x10: ("busy", 1), 0x12: ("pend", 1.0, "ok")}
    c = Car(FIVE, beh); o = run(c, ["run", "all"], br); u = units(o)
    check("fault still present: back", u[0x29]["v"] == 1 and u[0x29]["after"] == 2, o); check("refused with 22", u[0x40]["v"] == 2 and u[0x40]["nrc"] == 0x22 and u[0x40]["after"] == 2 and c.asked[0x40] == 1)
    check("silent unit asked once, the new scan says what it did", u[0x01]["res"] == 4 and c.asked[0x01] == 1 and u[0x01]["v"] == 1, u[0x01]); check("busy once: second try", u[0x10]["v"] == 0 and c.asked[0x10] == 2)
    check("78, then 54", u[0x12]["v"] == 0 and u[0x12]["res"] == 2); check("own check before every try", c.unsafe() == 0); c.close()
    c = Car({0x12: 1, 0x29: 1, 0x40: 1}, {0x29: ("pend", 0, "silent")}); o = run(c, ["run", "all"], br); u = units(o)
    check("78, then nothing: no answer, once, the run goes on", u[0x29]["res"] == 4 and c.asked[0x29] == 1 and u[0x40]["v"] == 0, o); c.close()
    for x in (0x31, 0x33):
        c = Car({0x12: 1, 0x29: 1}, {0x29: ("nrc", x)}); u = units(run(c, ["run", "29"], br)); check("one unit, refused with %02X" % x, len(u) == 1 and u[0x29]["nrc"] == x and u[0x29]["v"] == 2 and 0x12 not in c.asked); c.close()
    c = Car({0x12: 1, 0x29: 1, 0x40: 1, 0x01: 1}, {a: ("busy", 99) for a in (0x12, 0x29, 0x40, 0x01)}); o = run(c, ["run", "all"], br)
    check("three units in a row busy: stop, 15 tries, no more", end(o)[0] == BUSY and sum(c.asked.values()) == 15 and 0x01 not in c.asked and c.unsafe() == 0, o); c.close()
    c = Car(FIVE, move_after=2); o = run(c, ["run", "all"], br); u = units(o)
    check("the car rolls during the run: nothing further leaves, the new scan runs", end(o)[0] == MOVING and len(c.clears()) == 2 and end(o)[1] == 1 and sum(x["v"] == 4 for x in u.values()) == 3, o); c.close()
    c = Car(FIVE, park_after=2, form6=True); o = run(c, ["run", "all"], br); check("leaves Park during the run", end(o)[0] == NOTPARK and len(c.clears()) == 2, o); c.close()
    c = Car(FIVE, lat=0.03); o = run(c, ["run", "all", "stop=2"], br); check("STOP after two units", end(o)[0] == STOP and 2 <= len(c.clears()) <= 3 and end(o)[1] == 1, o); c.close()
    for s, g in ((5, 0), (0, 3), (0, 2)):
        c = Car(FIVE, speed=s, gear=g); o = run(c, ["run", "all"], br); check("speed %d, gear %d: blocked" % (s, g), "blocked" in o and not c.clears(), o); c.close()

print("link lost during the run")
c = Car(FIVE)
c.on_clear = lambda n: n == 2 and subprocess.run(["pkill", "-9", "-x", "diagbridge-host"])
o = run(c, ["run", "all"], BRIDGE); u = units(o)
check("the link program dies: the unit in work is 'no answer', nothing further", end(o)[0] == LOST and len(c.clears()) == 2 and sum(x["res"] == 5 for x in u.values()) == 3, o); c.close()

print("the link program of package 33 beside the new app")
c = Car(FIVE)
if OLD != "-": o = run(c, ["run", "all"], OLD); check("recognised, nothing sent, not 'conditions not correct'", end(o)[0] == OLDLINK and not c.clears() and all(x["res"] == 5 for x in units(o).values()), o); c.close()

print("what the link program refuses, before anything reaches the car")
G = ["12:010D", "18:22DA2E", "12:225542"]
def raw(car, *a, **k): return re.findall(r"raw (\S+) -> (-?\d+) (\w\w)", run(car, ["raw"] + list(a), BRIDGE, **k))
c = Car(FIVE); o = raw(c, "29:14FFFFFF", "12:14FFFFFF"); check("clear without any check", all(x[1:] == ("-2", "FB") for x in o) and not c.clears(), o); c.close()
c = Car(FIVE); o = raw(c, *(G + ["29:14FFFFFF", "40:14FFFFFF"])); check("one check, one clear", o[3][1] == "1" and o[4][1:] == ("-2", "FB") and c.clears() == [(0x29, "14FFFFFF")], o); c.close()
c = Car(FIVE); o = raw(c, *(G + ["sleep:4300", "29:14FFFFFF"])); check("check older than four seconds", o[-1][1:] == ("-2", "FB") and not c.clears(), o); c.close()
c = Car(FIVE); o = raw(c, *(G + ["new", "29:14FFFFFF"])); check("check of another connection", o[-1][1:] == ("-2", "FB") and not c.clears(), o); c.close()
c = Car(FIVE, speed=3); o = raw(c, *(G + ["29:14FFFFFF"])); check("rolling", o[-1][1:] == ("-2", "FB") and not c.clears(), o); c.close()
c = Car(FIVE, gear=3); o = raw(c, *(G + ["29:14FFFFFF"])); check("in D", o[-1][1:] == ("-2", "FB") and not c.clears(), o); c.close()
c = Car(FIVE); o = raw(c, *(G[:2] + ["29:14FFFFFF"])); check("00 00 without the engine unit's word", o[-1][1:] == ("-2", "FB") and not c.clears(), o); c.close()
BAD = ["29:14FFFF33", "12:14FFFF33", "12:14000000", "12:14FFFF", "12:14FFFFFFFF", "12:14", "29:14FFFFFF00", "DF:14FFFFFF", "EF:14FFFFFF", "F1:14FFFFFF", "43:14FFFF33", "44:14FFFF"]
c = Car(FIVE); a = []
for b in BAD: a += G + [b]
o = [x for x in raw(c, *a) if ":14" in x[0]]; check("every other form of service 14, also with a good check", len(o) == len(BAD) and all(x[1:] == ("-2", "FA") for x in o) and not c.clears(), o); c.close()
NEVER = ["12:31010F06", "29:31010F06", "40:31010F06", "43:31010F06", "12:31011060", "29:31011060", "12:2701", "29:1003", "40:2ED5E60505",
         "43:2E404C00", "43:2EE3ED00", "43:2E300000", "43:2EDA7200", "44:2E404400", "44:2E404500", "44:2E405200", "44:2E405300", "43:2ED7AB00", "43:3101AFF3", "43:3101A549", "43:3101A54A", "43:3101A54D", "43:3101A550", "43:3101A532", "43:1101", "44:1103",
         "43:3101A54B065AFF", "43:3101A54B06650F", "43:3101A54B015A0F", "43:3101A54F079E14FF"]
c = Car(FIVE); a = []
for b in NEVER: a += G + [b]
o = [x for x in raw(c, *a) if x[0] in NEVER]; got = [(e, u.hex()) for _, e, u in c.log if u[0] in (0x31, 0x2E, 0x27, 0x10, 0x11)]
check("must never be sent: hidden info memory, permanent codes, Light Owl's list", len(o) == len(NEVER) and all(x[1] == "-2" and x[2] == "22" for x in o) and not got, (o, got)); check("...and it says so in the log", "REFUSED" in run(c, ["raw", "29:14FFFF33"], BRIDGE) + c.blog); c.close()
# package 35: a command that moves or dims a lamp needs 'speed 0' and 'Park' on its own connection; stops and reads always pass
AIM, PWM, DIS = "43:3101A54F079E140A", "44:3101A54B0A470F", "43:2ED6DC00030A"
STOP, RD = ["43:3102A54F", "44:3102A54B", "43:2ED6DC000300"], ["43:3103A54F", "44:22D7A7"]
def lamp_sent(car): return [(e, u.hex().upper()) for _, e, u in car.log if e in (0x43, 0x44) and (u[:2] == b"\x31\x01" or (u[:1] == b"\x2e" and u[-1:] != b"\x00"))]
c = Car(FIVE); o = raw(c, AIM, PWM, DIS); check("lamp command without any check", all(x[1:] == ("-2", "FB") for x in o) and not lamp_sent(c), (o, lamp_sent(c))); c.close()
c = Car(FIVE); o = raw(c, *(STOP + RD)); got = [e for _, e, u in c.log if e in (0x43, 0x44)]; check("lamp stop commands and reads pass without a check", len(got) == 5 and not any(x[2] in ("FB", "22") and x[1] == "-2" for x in o), (o, got)); c.close()
c = Car(FIVE); o = raw(c, *(G + [AIM, PWM, DIS, AIM])); check("one check, several lamp commands", len(lamp_sent(c)) == 4 and not any(x[2] == "FB" for x in o), (o, lamp_sent(c))); c.close()
c = Car(FIVE); o = raw(c, *(G + ["sleep:9300", AIM])); check("lamp check older than nine seconds", o[-1][1:] == ("-2", "FB") and not lamp_sent(c), o); c.close()
c = Car(FIVE); o = raw(c, *(G + ["new", AIM])); check("lamp check of another connection", o[-1][1:] == ("-2", "FB") and not lamp_sent(c), o); c.close()
c = Car(FIVE, speed=3); o = raw(c, *(G + [AIM])); check("lamp command while rolling", o[-1][1:] == ("-2", "FB") and not lamp_sent(c), o); c.close()
c = Car(FIVE, gear=3); o = raw(c, *(G + [AIM])); check("lamp command in D", o[-1][1:] == ("-2", "FB") and not lamp_sent(c), o); c.close()
c = Car(FIVE); o = raw(c, *(G[:2] + [AIM])); check("lamp command: 00 00 without the engine unit's word", o[-1][1:] == ("-2", "FB") and not lamp_sent(c), o); c.close()
c = Car(FIVE); o = raw(c, *(G + ["29:14FFFFFF", AIM])); check("a clear does not use up the lamp check", len(lamp_sent(c)) == 1 and c.clears() == [(0x29, "14FFFFFF")], (o, lamp_sent(c))); c.close()
c = Car(FIVE); run(c, ["raw", AIM], BRIDGE); lg = c.blog; check("...and a refused lamp command is in the log", "REFUSED" in lg and "lamp command" in lg, lg[-300:]); c.close()
c = Car(FIVE); o = run(c, ["raw", "build"], BRIDGE); check("build number", re.search(r"build 9 [1-9]", o), o)
if OLD != "-": o = run(c, ["raw", "build"], OLD); check("an older one stays silent", "build 0 -1" in o, o)

print("paused after repeated restarts")
ram = "/tmp/healthe2e/owl_pause"
open(ram, "w").write("OWLP1 %010d 1 3 0\n" % os.getpid())
e2 = dict(OWLPAUSE_RAM=ram)
o = run(c, ["raw", "12:010D"], BRIDGE, env_extra=e2); check("no link while the apps are paused", "noconnect" in o, o)
p = subprocess.Popen([BRIDGE, "--port", "43399", "--log", "/tmp/healthe2e/b.log"], env=dict(os.environ, DIAGBRIDGE_FAKE="up", **e2)); time.sleep(1.0)
check("the link program does not start by itself, whoever starts it", p.poll() == 0 and "paused" in open("/tmp/healthe2e/b.log").read())
open(ram, "w").write("OWLP1 %010d 0 3 0\n" % os.getpid())
p = subprocess.Popen([BRIDGE, "--port", "43398", "--log", "/tmp/healthe2e/b2.log"], env=dict(os.environ, DIAGBRIDGE_FAKE="up", **e2)); time.sleep(1.2); alive = p.poll() is None
open(ram, "w").write("OWLP1 %010d 1 3 0\n" % os.getpid()); time.sleep(3.2); check("one that already runs leaves", alive and p.poll() is not None)
if p.poll() is None: p.kill()
os.remove(ram); c.close()

print("time, with the real programs")
for n, lat in ((1, 0.06), (10, 0.06), (25, 0.06), (10, 1.2)):
    from_h = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "src", "health_addr.h")).read().split("HU_ADDR[HU_N] = {")[1])][:n]
    c = Car({a: 2 for a in from_h}, lat=lat); o = run(c, ["run", "all"], BRIDGE, timeout=900); e = end(o)
    check("%d units at %d ms" % (n, lat * 1000), e[0] == DONE and len(c.clears()) == n and all(x["v"] == 0 for x in units(o).values()) and c.unsafe() == 0, o)
    print("  %2d units, %4d ms per request: %.1f s with the pause of 2 s and the new scan" % (n, lat * 1000, e[4] / 1000 if e[4] else -1)); c.close()

print("clear end to end: %d/%d checks passed%s" % (checks - fails, checks, "  -- CHECK(S) FAILED" if fails else ""))
sys.exit(1 if fails else 0)
