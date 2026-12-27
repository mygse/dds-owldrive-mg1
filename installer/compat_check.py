#!/usr/bin/env python3
"""Compatibility check: which OwlDrive apps can work on THIS car?

This computer asks the car's control units directly over the ENET cable (no head unit, no SSH, nothing installed):
  check        read requests only (services 22, 01 and 19) - the same values the apps ask for, one verdict per app;
  xdrive test  the one command xDrive Owl sends (2E DBE1 to the stability control). Only at 0 km/h in Park. It switches to
               the other mode, reads the mode back and returns the car to the mode it was in. The car itself goes back to
               all-wheel drive at the next ignition cycle in any case.
The vehicle number in the gateway's answer is never printed, so the report can be shared."""
import socket
import struct
import time

DME, EGS, LMV, DSC = 0x12, 0x18, 0x19, 0x29
BDC, LAMP_L, LAMP_R = 0x40, 0x43, 0x44
UNIT = {DME: "engine unit", EGS: "gearbox unit", LMV: "transfer case unit", DSC: "stability control",
        BDC: "body controller", LAMP_L: "left headlight unit", LAMP_R: "right headlight unit"}
READ_ONLY = (0x22, 0x01, 0x19)
KNOWN_DME = {0x0F26B4: "driven on the development car", 0x0F2426: "known type", 0x0F2427: "known type", 0x0F2428: "known type",
             0x0F242A: "known type", 0x0F25A0: "known type", 0x0F25A2: "known type", 0x0F2930: "known type"}
KNOWN_DSC = {0x0F2100: "driven on the development car"}
NRC = {0x10: "general reject", 0x11: "service not supported", 0x12: "function not supported", 0x13: "wrong length", 0x21: "busy",
       0x22: "conditions not correct", 0x24: "wrong order", 0x25: "no answer from the unit behind the gateway", 0x31: "not known to this unit",
       0x33: "locked", 0x72: "programming failure", 0x7E: "not in this session", 0x7F: "service not in this session"}
NOT_THERE = (0x11, 0x12, 0x13, 0x31, 0x7E, 0x7F)      # a clear "this unit does not have it"; everything else may be temporary

# value -> (what the report calls it, the requests that can deliver it: one is enough)
R = lambda ecu, text, n=1: (ecu, bytes.fromhex(text), n)
VALUES = {
    "block":    ("engine data block", [R(DME, "224000", 27)]),
    "rpm":      ("engine speed", [R(DME, "010C", 2), R(DME, "224000", 27)]),
    "speed":    ("road speed", [R(DME, "010D")]),
    "coolant":  ("coolant temperature", [R(DME, "0105"), R(DME, "224000", 27)]),
    "intake":   ("intake air temperature", [R(DME, "010F"), R(DME, "224000", 27)]),
    "timing":   ("ignition timing", [R(DME, "010E"), R(DME, "224000", 27)]),
    "lambda":   ("AFR", [R(DME, "0134", 2)]),
    "railobd":  ("rail pressure", [R(DME, "0123", 2)]),
    "ambient":  ("outside pressure", [R(DME, "0133")]),
    "boost":    ("boost", [R(DME, "224205", 2)]),
    "boost_t":  ("boost target", [R(DME, "224AB0", 2)]),
    "afr":      ("AFR", [R(DME, "225640", 2)]),
    "afr_t":    ("AFR target", [R(DME, "224704", 2)]),
    "rail":     ("rail pressure", [R(DME, "225658", 2)]),
    "rail_t":   ("rail pressure target", [R(DME, "2256C1", 2)]),
    "timing_t": ("timing target", [R(DME, "2259FD")]),
    "retard":   ("knock retard", [R(DME, "22554A", 2)]),
    "torque":   ("torque", [R(DME, "225717", 2)]),
    "cool_t":   ("coolant target", [R(DME, "224310", 2)]),
    "misfire":  ("misfire counters", [R(DME, "224B23", 2)]),
    "oil_t":    ("oil temperature", [R(DME, "225822"), R(DME, "224402", 2)]),
    "oil_p":    ("oil pressure", [R(DME, "22586F", 2), R(DME, "224436", 2)]),
    "airmass":  ("air mass", [R(DME, "224ABC", 2), R(DME, "225511", 2)]),
    "g_long":   ("g-meter, acceleration", [R(DME, "225532", 2)]),
    "g_lat":    ("g-meter, cornering", [R(DME, "224812", 2)]),
    "trans":    ("gearbox temperature", [R(EGS, "22DA12", 2), R(EGS, "22D9D0"), R(DME, "224650"), R(DME, "224150", 22)]),
    "gear":     ("gear", [R(DME, "22564F")]),
    "pedal":    ("accelerator pedal", [R(DME, "225814", 2), R(DME, "0149")]),
    "park":     ("Park position", [R(EGS, "22DA2E", 2)]),
    "ratio":    ("gearbox shaft speeds", [R(EGS, "22DA2A", 4)]),
    "mode":     ("drive mode", [R(DSC, "22DBE1")]),
    "front":    ("front axle torque", [R(LMV, "22DB32", 2), R(DSC, "22A155", 2)]),
    "lamp_l":   ("left headlight values", [R(LAMP_L, "22D7A7", 48)]),
    "lamp_r":   ("right headlight values", [R(LAMP_R, "22D7A7", 48)]),
    "level":    ("headlight level the car asks for", [R(BDC, "22D54D", 14)]),
    "faults":   ("fault memory", [R(DME, "1902AF", 0)]),
}
# app -> (title, values it cannot work without, values it can do without)
APPS = [
    ("SportOwl", "Sport Owl", ("boost", "torque", "rpm", "speed", "ambient"), ("oil_t", "g_long", "g_lat")),
    ("TrackOwl", "Track Owl", ("rpm", "speed", "coolant"), ("boost", "ambient", "oil_t", "oil_p", "trans", "intake", "timing", "lambda", "railobd")),
    ("TuningOwl", "Tuning Owl", ("block", "boost", "afr", "rail"), ("ambient", "torque", "retard", "boost_t", "afr_t", "rail_t", "timing_t", "cool_t", "oil_t", "oil_p", "trans", "misfire")),
    ("DynoOwlFS", "Dyno Owl", ("rpm", "torque"), ("pedal", "gear", "boost", "boost_t", "ambient", "timing", "retard", "afr", "oil_t", "intake")),
    ("LightOwlFS", "Light Owl", ("lamp_l", "lamp_r", "level", "speed", "park"), ()),
    ("LaunchOwl", "Launch Owl", ("speed",), ()),
    ("HealthOwl", "Health Owl", ("faults",), ()),
    ("XDriveOwl", "xDrive Owl, live page", ("mode", "front", "rpm", "speed"), ("gear", "torque", "ratio")),
]


class Link:
    """HSFZ over the ENET cable, straight to the car's gateway."""

    def __init__(self, host, sources):
        last = None
        for src in [None] + list(sources):
            s = socket.socket()
            s.settimeout(4)
            try:
                if src:
                    s.bind((src, 0))
                s.connect((host, 6801))
                self.s = s
                return
            except OSError as e:
                last = e
                s.close()
        raise OSError("no connection to %s:6801 (%s)" % (host, last))

    def _exact(self, n):
        b = b""
        while len(b) < n:
            d = self.s.recv(n - len(b))
            if not d:
                raise OSError("the gateway closed the connection")
            b += d
        return b

    def ask(self, ecu, uds, wait=2.5):
        """The unit's own reply, or None when it stays silent."""
        body = bytes([0xF4, ecu]) + uds
        self.s.sendall(struct.pack(">IH", len(body), 1) + body)
        end = time.monotonic() + wait
        hard = end + 5
        while True:
            left = min(end, hard) - time.monotonic()
            if left <= 0:
                return None
            self.s.settimeout(max(left, 0.05))
            try:
                ln, ctrl = struct.unpack(">IH", self._exact(6))
                if ln > 8192:
                    raise OSError("unexpected data from the gateway")
                self.s.settimeout(4)
                data = self._exact(ln)
            except socket.timeout:
                return None
            if ctrl != 1 or len(data) < 3 or data[0] != ecu:
                continue
            rep = data[2:]
            if rep[0] == 0x7F:
                if len(rep) < 3 or rep[1] != uds[0]:
                    continue
                if rep[2] == 0x78:                          # "answer follows"
                    end = time.monotonic() + wait
                    continue
                return rep
            if rep[0] != uds[0] + 0x40 or (uds[0] in (0x22, 0x2E) and rep[1:3] != uds[1:3]) or (uds[0] == 0x01 and rep[1:2] != uds[1:2]):
                continue                                    # an answer to something else
            return rep

    def close(self):
        self.s.close()


def is_gateway(reply, ip):
    """The same rule the apps use: a link-local address that identifies itself as DIAGADR10."""
    p = [int(x) for x in ip.split(".")]
    i = reply.find(b"DIAGADR10")
    return (p[0], p[1]) == (169, 254) and p[2] not in (0, 255) and reply[4:6] == b"\x00\x11" and i > 0 and not reply[i + 9:i + 10].isdigit()


def discover(sources):
    """Find the gateway's address; '' when there is none (or more than one)."""
    found = set()
    for src in list(sources) or [""]:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            s.bind((src, 0))
            s.sendto(b"\x00\x00\x00\x00\x00\x11", ("169.254.255.255", 6811))
            end = time.monotonic() + 1.2
            while time.monotonic() < end:
                s.settimeout(max(end - time.monotonic(), 0.05))
                data, who = s.recvfrom(1024)
                if is_gateway(data, who[0]):
                    found.add(who[0])
        except OSError:
            pass
        finally:
            s.close()
    return found.pop() if len(found) == 1 else ""


def why(rep):
    if rep is None:
        return "no answer"
    return "NRC %02X %s" % (rep[2], NRC.get(rep[2], "")) if rep[0] == 0x7F else "answer too short"


class Checker:
    def __init__(self, link, out=print):
        self.link, self.out, self.seen = link, out, {}

    def read(self, ecu, uds):
        """One read request, asked once per report; a temporary refusal or silence gets a second try."""
        assert uds[0] in READ_ONLY, "read requests only"
        if (ecu, uds) not in self.seen:
            rep = self.link.ask(ecu, uds)
            if rep is None or (rep[0] == 0x7F and rep[2] not in NOT_THERE):
                time.sleep(0.3)
                rep = self.link.ask(ecu, uds)
            self.seen[(ecu, uds)] = rep
        return self.seen[(ecu, uds)]

    def value(self, key):
        """(state, reason): 'ok', 'absent' (every source says it does not exist) or 'unclear'."""
        reasons, absent = [], True
        for ecu, uds, n in VALUES[key][1]:
            rep = self.read(ecu, uds)
            head = 3 if uds[0] == 0x22 else 2
            if rep is not None and rep[0] != 0x7F and len(rep) >= head + n:
                return "ok", ""
            if rep is None or (rep[0] == 0x7F and rep[2] not in NOT_THERE):
                absent = False
            reasons.append("%s %s: %s" % (UNIT[ecu], uds.hex().upper(), why(rep)))
        return ("absent" if absent else "unclear"), "; ".join(reasons)

    def index(self, ecu):
        rep = self.read(ecu, b"\x22\xF1\x50")
        return int.from_bytes(rep[-3:], "big") if rep and rep[0] == 0x62 and len(rep) >= 6 else None

    def software(self, ecu):
        """Part list of a unit (22 F101): class, number, version. Nothing personal is in these fields."""
        rep = self.read(ecu, b"\x22\xF1\x01")
        if not rep or rep[0] != 0x62 or len(rep) < 7:
            return ""
        n, names, parts = rep[5] << 8 | rep[6], {1: "HWEL", 2: "HWAP", 5: "CAFD", 6: "BTLD", 8: "SWFL", 13: "SWFK"}, []
        if not 0 < n <= 30 or len(rep) < 7 + 8 * n:
            return ""
        for i in range(n):
            p = rep[7 + 8 * i:15 + 8 * i]
            parts.append("%s %s %d.%d.%d" % (names.get(p[0], "%02X" % p[0]), p[1:5].hex().upper(), p[5], p[6], p[7]))
        return ", ".join(parts)

    def units(self):
        self.out("Control units:")
        for ecu, known in ((DME, KNOWN_DME), (EGS, None), (DSC, KNOWN_DSC), (LMV, None)):
            idx = self.index(ecu)
            note = "" if known is None or idx is None else "  (%s)" % known.get(idx, "type not seen before")
            self.out("  %-20s %s%s" % (UNIT[ecu], "%06X" % idx if idx is not None else why(self.read(ecu, b"\x22\xF1\x50")), note))
        sw = self.software(DSC)
        self.out("  stability control software: %s" % (sw or "not readable"))
        return self.index(DME) is not None

    def apps(self):
        self.out("\nApps on this car:")
        result = {}
        for app, title, need, nice in APPS:
            state = {k: self.value(k) for k in need + nice}
            miss = [k for k in need if state[k][0] == "absent"]
            open_ = [k for k in need if state[k][0] == "unclear"]
            less = [k for k in nice if state[k][0] != "ok"]
            names = lambda ks: ", ".join(dict.fromkeys(VALUES[k][0] for k in ks))
            if miss:
                verdict, text = "NO", "does not work: this car does not deliver %s" % names(miss)
            elif open_:
                verdict, text = "UNCLEAR", "no clear answer for %s; run the check again with the engine running" % names(open_)
            elif less:
                verdict, text = "PARTLY", "works, without: %s" % names(less)
            else:
                verdict, text = "YES", "works, every value is there"
            result[app] = verdict
            self.out("  [%-7s] %-22s %s" % (verdict, title, text))
            for k in miss + open_ + less:
                self.out("              - %s" % state[k][1])
        mode = self.value("mode")
        if mode[0] == "ok":
            result["switch"] = "TEST"
            self.out("  [%-7s] %-22s %s" % ("TEST", "xDrive Owl, switch", "the drive mode can be read; only the xDrive switch test shows whether this car takes the command"))
        else:
            result["switch"] = "NO" if mode[0] == "absent" else "UNCLEAR"
            self.out("  [%-7s] %-22s %s" % (result["switch"], "xDrive Owl, switch", "the drive mode cannot be read (%s)" % mode[1]))
        known = self.index(DME) is not None
        result["ExhaustOwl"] = "TEST" if known else "UNCLEAR"
        self.out("  [%-7s] %-22s %s" % (result["ExhaustOwl"], "Exhaust Owl", "cannot be checked by reading: press Open and Closed in the app and listen"))
        return result

    # ---- the xDrive switch ----
    def fresh(self, ecu, text):
        rep = self.link.ask(ecu, bytes.fromhex(text))
        return rep if rep and rep[0] != 0x7F else None

    def transfer_case(self):
        """Two reads from the transfer case unit, shown as they come. Read-only; no serial number is asked for."""
        self.out("\ntransfer case unit, its own view (for the developers; read only)")
        for text, what in (("22DFF4", "vehicle state"), ("22DFDE", "two-wheel-drive record")):
            rep = self.link.ask(LMV, bytes.fromhex(text))
            if not rep:
                shown = "no answer"
            elif rep[0] == 0x7F:
                shown = "refused, %s" % NRC.get(rep[2] if len(rep) > 2 else 0, "code %02X" % (rep[2] if len(rep) > 2 else 0))
            else:
                shown = rep[3:].hex().upper() or "empty"
            self.out("  %-24s %s" % (what + ":", shown))

    def parked(self):
        """The rule of xdrive_g30.c: 0 km/h, and Park confirmed by the gearbox unit (two units when it answers 00 00)."""
        v = self.fresh(DME, "010D")
        if not v or len(v) < 3 or v[2] != 0:
            return False
        p = self.fresh(EGS, "22DA2E")
        if not p or len(p) < 5 or p[3] != 0:
            return False
        if p[4] in (6, 1):
            return True
        q = self.fresh(DME, "225542") if p[4] == 0 else None
        return bool(q and len(q) >= 4 and q[3] == 4)

    def mode(self):
        rep = self.fresh(DSC, "22DBE1")
        return None if not rep or len(rep) < 4 else (1 if rep[3] else 0)

    def switch(self, value, tries=10, pause=1.0):
        """Send the command until it is taken. Returns (confirmed, list of answers)."""
        answers = []
        for i in range(tries):
            if not self.parked():                       # checked again before EVERY command
                answers.append("stopped: the car is no longer at 0 km/h in Park")
                return False, answers
            rep = self.link.ask(DSC, bytes([0x2E, 0xDB, 0xE1, value]), wait=3)
            answers.append("accepted" if rep and rep[0] == 0x6E else why(rep))
            if not (rep and rep[0] == 0x7F and rep[2] == 0x21):
                break
            if i + 1 < tries:
                time.sleep(pause)
        end = time.monotonic() + 3
        while time.monotonic() < end:                   # also without an answer: the mode itself decides
            if self.mode() == value:
                return True, answers
            time.sleep(0.25)
        return False, answers

    def xdrive_test(self, tries=10, pause=1.0):
        name = {0: "rear-wheel drive", 1: "all-wheel drive"}
        idx = self.index(DSC)
        self.out("\nxDrive switch test, straight over the cable (the head unit is not involved)")
        self.out("  stability control: %s" % ("%06X" % idx if idx is not None else "no answer"))
        self.out("  software: %s" % (self.software(DSC) or "not readable"))
        before = self.mode()
        if before is None:
            self.out("\n==> NOT POSSIBLE: this stability control does not report a drive mode. Nothing was sent.")
            return "no-mode"
        rpm = self.fresh(DME, "010C")
        self.out("  mode now: %s, engine %s" % (name[before], "unknown" if not rpm or len(rpm) < 4 else "running" if rpm[2] or rpm[3] else "off"))
        self.transfer_case()
        if not self.parked():
            self.out("\n==> NOT STARTED: the car must stand still with the selector in Park. Nothing was sent.")
            return "not-parked"
        try:
            ok, ans = self.switch(1 - before, tries, pause)
            self.out("  to %s: %s" % (name[1 - before], self.short(ans)))
        finally:
            try:
                now = self.mode()
                if now != before:                       # back to where the car was, whatever happened above
                    back, ans2 = self.switch(before, tries, pause)
                    self.out("  back to %s: %s" % (name[before], self.short(ans2)))
                    self.out("  mode now: %s" % (name[before] if back else "NOT confirmed. Switch the ignition off and on: the car then returns to all-wheel drive by itself."))
            except OSError:                             # contact lost after a command may have been sent: say what state the car may be in
                self.out("\n  WARNING: contact with the car was lost during the switch test. The car may still be in %s.\n"
                         "  Switch the ignition off and on: the car then returns to all-wheel drive by itself." % name[1 - before])
                raise
        if ok:
            self.out("\n==> THE SWITCH WORKS over the cable on this car. If the app on the head unit still fails, the head unit's own\n"
                     "    cable-free link is what refuses the command.")
            return "works"
        if any("NRC" in a for a in ans):
            running = bool(rpm and len(rpm) >= 4 and (rpm[2] or rpm[3]))
            self.out("\n==> THE STABILITY CONTROL ITSELF REFUSES the command on this car (last answer: %s).\n"
                     "    The head unit is not the cause.%s" % (ans[-1],
                     "\n    The engine is running. On most cars the switch is accepted only with the engine off:\n"
                     "    switch the engine off, ignition on, and run this test again." if running else " Please send this report."))
            return "refused"
        self.out("\n==> NOT CONFIRMED (%s). Please send this report." % ans[-1])
        return "unconfirmed"

    @staticmethod
    def short(ans):
        out = []
        for a in ans:
            if out and out[-1][0] == a:
                out[-1][1] += 1
            else:
                out.append([a, 1])
        return ", then ".join(a if n == 1 else "%s (%d times)" % (a, n) for a, n in out)


def open_link(gateway, sources):
    host = "" if not gateway or gateway == "auto" else gateway
    found = discover(sources)
    if found:
        host = found                                    # the car's own answer beats a typed or preset address
    if not host:
        raise OSError("no car found on the network cable")
    return Link(host, sources), host


def run(gateway, sources, test_xdrive=False, opener=open_link, out=print, tries=10, pause=1.0):
    """Returns the verdicts, or None when the car could not be reached."""
    out("Compatibility check over the ENET cable. " + ("This sends the xDrive switch command." if test_xdrive else "Only read requests are sent."))
    try:
        link, host = opener(gateway, sources)
    except OSError as e:
        out("\nSTOP: the car's gateway does not answer (%s).\n  - ENET cable in the OBD port and in this computer?\n  - Ignition on?\n"
            "  - If it still fails, choose the right network adapter in the connection settings." % e)
        return None
    try:
        c = Checker(link, out)
        out("  gateway found\n")
        if test_xdrive:
            return {"test": c.xdrive_test(tries, pause)}
        if not c.units():
            out("\nSTOP: the engine unit does not answer. Switch the ignition on and run the check again.")
            return None
        res = c.apps()
        c.transfer_case()
        out("\nThe check asks over the cable. Without the cable the apps use the head unit's own link; 'Cable-free test' shows whether that\n"
            "link is up. This report contains no vehicle number and can be shared.")
        return res
    except OSError as e:
        out("\nSTOP: lost contact with the car (%s)." % e)
        return None
    finally:
        link.close()
