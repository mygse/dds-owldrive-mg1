#!/usr/bin/env python3
"""Host test of build/deploy/compat_check.py against a simulated car (real sockets, no car)."""
import os, socket, struct, sys, threading
HERE = os.path.dirname(os.path.abspath(__file__))
for d in (os.path.join(HERE, "..", "build", "deploy"), os.path.join(HERE, "..", "..", "installer"), os.path.join(HERE, "..", "installer")):
    if os.path.isfile(os.path.join(d, "compat_check.py")): sys.path.insert(0, d); break
import compat_check as cc

class Car:
    def __init__(self, **kw):
        self.mode, self.speed, self.park, self.sel, self.busy, self.refuse, self.gone, self.silent = 1, 0, (0, 0), 4, 0, 0, set(), set()
        self.stuck = False; self.move_after = None; self.log = []
        self.__dict__.update(kw)
        self.srv = socket.socket(); self.srv.bind(("127.0.0.1", 0)); self.srv.listen(1)
        threading.Thread(target=self.serve, daemon=True).start()
    def answer(self, ecu, u):
        key = u.hex().upper(); self.log.append((ecu, key))
        if (ecu, key) in self.silent: return []
        if (ecu, key) in self.gone or key in self.gone: return [bytes([0x7F, u[0], 0x31])]
        if u[0] == 0x2E:
            writes = sum(1 for e, k in self.log if k.startswith("2E"))
            if self.move_after and writes >= self.move_after: self.speed = 9
            if self.refuse: return [bytes([0x7F, 0x2E, self.refuse])]
            if self.busy: self.busy -= 1; return [bytes([0x7F, 0x2E, 0x21])]
            if not self.stuck: self.mode = u[3]
            return [b"\x7f\x2e\x78", b"\x6e" + u[1:3]]
        if key == "22DBE1": return [b"\x62\xdb\xe1" + bytes([self.mode])]
        if key == "22F150": return [b"\x62\xf1\x50" + (b"\x0f\x21\x00" if ecu == 0x29 else b"\x0f\x26\xb4")]
        if key == "22F101": return [b"\x62\xf1\x01\x01\x01\x00\x01\x08" + bytes.fromhex("00003D0A") + b"\x0f\x02\x21" + b"\x00" * 20]
        if key == "010D": return [b"\x41\x0d" + bytes([self.speed])]
        if key == "22DA2E": return [b"\x62\xda\x2e" + bytes(self.park)]
        if key == "225542": return [b"\x62\x55\x42" + bytes([self.sel])]
        if u[0] in (0x22,): return [b"\x62" + u[1:3] + b"\x01" * 60]
        if u[0] == 0x01: return [b"\x41" + u[1:2] + b"\x10\x10\x10\x10"]
        if u[0] == 0x19: return [b"\x59\x02\xff"]
        return [bytes([0x7F, u[0], 0x11])]
    def serve(self):
        c, _ = self.srv.accept()
        try:
            while True:
                h = c.recv(6, socket.MSG_WAITALL)
                if len(h) < 6: return
                n, _ = struct.unpack(">IH", h); b = c.recv(n, socket.MSG_WAITALL)
                c.sendall(struct.pack(">IH", n, 2) + b)                              # the gateway's echo
                c.sendall(struct.pack(">IH", 5, 1) + bytes([b[1], 0xF4, 0x62, 0x99, 0x99]))   # a late answer to something else
                for r in self.answer(b[1], b[2:]): c.sendall(struct.pack(">IH", len(r) + 2, 1) + bytes([b[1], 0xF4]) + r)
        except OSError: pass

def go(car, test=False, tries=4):
    lines = []
    def opener(g, s):
        l = cc.Link.__new__(cc.Link); l.s = socket.create_connection(car.srv.getsockname()); return l, "x"
    ask = cc.Link.ask
    cc.Link.ask = lambda self, e, u, wait=2.5: ask(self, e, u, 0.3)
    try: res = cc.run("auto", [], test, opener, lines.append, tries, 0.01)
    finally: cc.Link.ask = ask
    return res, "\n".join(lines), [k for _, k in car.log]

fails = []
def check(n, ok, more=""):
    print(("  OK   " if ok else "  FAIL ") + n + ("" if ok else "  " + str(more))); fails.extend([] if ok else [n])

c = Car(); r, t, log = go(c)
check("complete car: every app works", all(r[a] == "YES" for a in ("SportOwl", "TrackOwl", "TuningOwl", "DynoOwlFS", "LightOwlFS", "LaunchOwl", "HealthOwl", "XDriveOwl")), r)
check("the check sends read requests only", all(k[:2] in ("22", "01", "19") for k in log), log)
check("switch is left to its own test, flap to the ear", r["switch"] == "TEST" and r["ExhaustOwl"] == "TEST")
check("unit type and software part are in the report", "0F2100" in t and "SWFL 00003D0A 15.2.33" in t)
check("every request is asked once", len(log) == len(set((e, k) for e, k in c.log)))
c = Car(gone={"225822", "224402"}); r, t, _ = go(c)
check("no oil temperature: partly, and the report names it", r["SportOwl"] == "PARTLY" and "without: oil temperature" in t)
c = Car(gone={"22DA12", "22D9D0"}); r, t, _ = go(c)
check("second source is enough (gearbox temperature from the engine unit)", r["TrackOwl"] == "YES")
c = Car(gone={"22DBE1", "22DB32", "22A155"}); r, t, _ = go(c)
check("rear-wheel drive car: xDrive Owl does not work, the rest does", r["XDriveOwl"] == "NO" and r["switch"] == "NO" and r["SportOwl"] == "YES")
c = Car(silent={(0x12, "010D")}); r, t, log = go(c)
check("a silent unit is 'unclear', never 'does not work'", r["LaunchOwl"] == "UNCLEAR" and log.count("010D") == 2, r)
c = Car(silent={(0x12, "22F150")}); r, t, _ = go(c)
check("engine unit silent: stops and says ignition", r is None and "ignition" in t)

W = lambda log: [k for k in log if k.startswith("2E")]
c = Car(); r, t, log = go(c, True)
check("switch works: RWD and back to AWD, one command each", r["test"] == "works" and W(log) == ["2EDBE100", "2EDBE101"] and c.mode == 1, (r, W(log)))
c = Car(mode=0); r, t, log = go(c, True)
check("a car in RWD ends in RWD again", r["test"] == "works" and W(log) == ["2EDBE101", "2EDBE100"] and c.mode == 0)
c = Car(busy=2); r, t, log = go(c, True)
check("busy twice, then taken", r["test"] == "works" and "busy (2 times), then accepted" in t and c.mode == 1, t)
c = Car(busy=99); r, t, log = go(c, True)
check("always busy: refused by the stability control, tries limited, mode untouched", r["test"] == "refused" and len(W(log)) == 4 and c.mode == 1 and "ITSELF REFUSES" in t, (r, W(log)))
c = Car(refuse=0x22); r, t, log = go(c, True)
check("a clear refusal is not repeated", r["test"] == "refused" and len(W(log)) == 1)
c = Car(stuck=True); r, t, log = go(c, True)
check("accepted but mode unchanged: not confirmed", r["test"] == "unconfirmed" and c.mode == 1)
for n, kw in (("rolling", {"speed": 5}), ("in D", {"park": (3, 3), "sel": 5}), ("units disagree about Park", {"sel": 5}), ("gearbox silent", {"silent": {(0x18, "22DA2E")}}), ("speed unknown", {"silent": {(0x12, "010D")}})):
    c = Car(**kw); r, t, log = go(c, True)
    check("%s: no command is sent" % n, r["test"] == "not-parked" and not W(log))
c = Car(gone={"22DBE1"}); r, t, log = go(c, True)
check("no drive mode: no command is sent", r["test"] == "no-mode" and not W(log))
c = Car(busy=99, move_after=1); r, t, log = go(c, True)
check("car starts to move between two tries: no further command", len(W(log)) == 1 and "no longer at 0 km/h" in t, W(log))
ok = b"\0\0\0\x32\0\x11DIAGADR10BMWMAC0000BMWVINxxxx"
check("gateway rule: only DIAGADR10 on a link-local address", cc.is_gateway(ok, "169.254.110.80") and not cc.is_gateway(ok.replace(b"R10", b"R63"), "169.254.199.99") and not cc.is_gateway(ok, "192.168.1.5"))
print("\n" + ("ALL CHECKS PASSED" if not fails else "%d CHECK(S) FAILED" % len(fails))); sys.exit(1 if fails else 0)
