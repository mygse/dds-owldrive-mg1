#!/usr/bin/env python3
"""Mock DSC + DME + EGS HSFZ gateway to host-test the FINAL XDriveControl worker (xdrive_g30.c) on the
PC (NO CAR). Verifies, bit-exact against our DSC_G30N SGBD decode (the project notes):

  * capability detection      22 DBE1 -> STAT_LMV_FUNKTION_AKTIV (0/1), NRC/short = not an xDrive DSC
  * status readback           22 DBE1 + routine A155 (front-axle Nm) + 22 F150 (DSC index, log)
  * control                   2E DBE1 <1|0>  (1=AWD, 0=RWD)  -- the single DSC write
  * gating                    stationary (DME 01 0D == 0) AND Park (EGS 22 DA2E)  -- write BLOCKED otherwise
  * confirmation              re-read 22 DBE1 until it matches; honest "RWD until next ignition cycle"
  * robustness                NRC-aware messages, 0x78 response-pending, accepted-but-unconfirmed, gateway down

Wire (same as the repo's other mocks): frame = >IH(len,ctrl) + body.
  request body = [0xF4, ecu, uds...]   reply body = [ecu, 0xF4, uds-reply...]
The gateway acks every request with ctrl=2 (echo) then sends ctrl=1 reply frame(s).

Usage: python3 test_xdrivecontrol_gateway.py <xdrive-test-binary>
"""
import socket, struct, subprocess, sys, threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./xdrive-test"

DSC, DME, EGS = 0x29, 0x12, 0x18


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


def nrc(sid, code=0x31):
    return bytes([0x7F, sid, code])


def handle(req, st):
    """Return a list of reply bodies (the bytes AFTER [ecu,0xF4]); usually one, two for 0x78-pending."""
    ecu, uds = req[1], bytes(req[2:])
    sid = uds[0] if uds else 0
    if ecu == DSC:
        if uds[:3] == b"\x22\xf1\x50":                       # DSC identification index
            if st["idx"] is None:
                return [nrc(0x22)]
            return [bytes([0x62, 0xf1, 0x50]) + int(st["idx"]).to_bytes(3, "big")]
        if uds[:3] == b"\x22\xdb\xe1":                       # LMV_FUNKTION active (capability + state)
            v = st["lmv"]
            if v is None:
                return [nrc(0x22, st.get("lmv_nrc", 0x31))]  # not an xDrive DSC -> negative response
            if v == "short":
                return [bytes([0x62, 0xdb, 0xe1])]           # positive but no data byte -> worker sees -1
            return [bytes([0x62, 0xdb, 0xe1, 1 if v else 0])]
        if uds[:3] == b"\x22\xa1\x55":                       # STAT_IST_VERTEILUNG_LAENGSMOMENT_WERT (Nm)
            if st["nm"] is None:
                return [nrc(0x22)]
            nm = int(st["nm"])
            return [bytes([0x62, 0xa1, 0x55, (nm >> 8) & 0xFF, nm & 0xFF])]
        if uds[:3] == b"\x2e\xdb\xe1" and len(uds) >= 4:     # THE control write
            if st.get("busy", 0) > 0:                       # busyRepeatRequest for the first N attempts
                st["busy"] -= 1
                if st.get("roll_after_busy"):                   # the car starts to roll after the first refused command
                    st["speed"] = st["roll_after_busy"]
                return [nrc(0x2e, 0x21)]
            if st.get("write_nrc") is not None:
                return [nrc(0x2e, st["write_nrc"])]
            reps = []
            if st.get("write_pending"):
                reps.append(nrc(0x2e, 0x78))                 # response pending, worker must keep waiting
            if st.get("write_sticks", True):
                st["lmv"] = uds[3]                           # transfer case actually moved
            reps.append(bytes([0x6e, 0xdb, 0xe1]))           # positive ack
            return reps
    elif ecu == DME:
        if uds[:2] == b"\x01\x0d":                           # OBD vehicle speed km/h
            return [bytes([0x41, 0x0d, int(st["speed"]) & 0xFF])]
        if uds[:3] == b"\x22\x55\x42" and st.get("sel") is not None:   # selector position as the engine unit sees it
            return [bytes([0x62, 0x55, 0x42, st["sel"] & 0xFF])]
    elif ecu == EGS:
        if uds[:3] == b"\x22\xda\x2e":                       # gear/park state
            p = st["park"]
            if p is None:
                return [nrc(0x22)]
            return [bytes([0x62, 0xda, 0x2e, p[0] & 0xFF, p[1] & 0xFF])]
    return [nrc(sid)]


def run(action, value, st, use_dead_port=False):
    """Serve one worker invocation; return (recorded request bodies, rc, ui_text)."""
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(8)
    port = srv.getsockname()[1]
    if use_dead_port:
        srv.close()                                          # free the port -> connect refused

    reqs = []

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(6)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ctrl = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    reqs.append(req)
                    ecu = req[1]
                    conn.sendall(frame(2, req))              # ack (ctrl=2, skipped by the core)
                    for rep in handle(req, st):
                        conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    if not use_dead_port:
        threading.Thread(target=gw, daemon=True).start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--action", action, "--value", str(value)]
    r = subprocess.run(args, capture_output=True, text=True, timeout=20)
    if not use_dead_port:
        srv.close()
    lines = (r.stdout or "").splitlines()
    rc = None
    for ln in lines:
        if ln.startswith("rc="):
            rc = int(ln[3:]); break
    text = "\n".join(l for l in lines if not l.startswith("rc="))
    return reqs, rc, text.strip()


# ---- request introspection helpers ----
def sent(reqs, ecu, uds_prefix):
    p = bytes(uds_prefix)
    return [bytes(q[2:]) for q in reqs if q[1] == ecu and bytes(q[2:2 + len(p)]) == p]


def wrote_2e(reqs):
    return sent(reqs, DSC, b"\x2e\xdb\xe1")


CHECKS = []


def expect(name, cond):
    CHECKS.append((name, bool(cond)))


def base(**kw):
    st = dict(lmv=1, idx=0x0F2533, nm=0, speed=0, park=(0, 6))
    st.update(kw)
    return st


def main():
    print("worker:", BIN)

    # S1 STATUS, AWD active, full data -----------------------------------------------------------
    reqs, rc, out = run("status", 1, base(lmv=1, idx=0x0F2533, nm=300))
    print("\n[S1] STATUS AWD:", repr(out), "rc=%s" % rc)
    expect("S1 rc=0", rc == 0)
    expect("S1 read 22 F150", sent(reqs, DSC, b"\x22\xf1\x50"))
    expect("S1 read 22 DBE1", sent(reqs, DSC, b"\x22\xdb\xe1"))
    expect("S1 read 22 A155", sent(reqs, DSC, b"\x22\xa1\x55"))
    expect("S1 says all-wheel drive", "all-wheel drive" in out)
    expect("S1 shows 300 Nm", "300 Nm" in out)
    expect("S1 shows DSC 0F2533", "0F2533" in out)
    expect("S1 no write attempted", not wrote_2e(reqs))

    # S2 STATUS, RWD, no index, no nm ------------------------------------------------------------
    reqs, rc, out = run("status", 1, base(lmv=0, idx=None, nm=None))
    print("[S2] STATUS RWD/min:", repr(out), "rc=%s" % rc)
    expect("S2 rc=0", rc == 0)
    expect("S2 says rear-wheel drive", "rear-wheel drive" in out)
    expect("S2 omits torque line (A155 absent)", "Nm" not in out)
    expect("S2 omits DSC index (F150 absent)", "DSC " not in out)

    # S3 STATUS, capability absent via NRC on DBE1 -----------------------------------------------
    reqs, rc, out = run("status", 1, base(lmv=None, lmv_nrc=0x31))
    print("[S3] STATUS no-cap(NRC):", repr(out), "rc=%s" % rc)
    expect("S3 rc=-1", rc == -1)
    expect("S3 refused w/ NRC 31", "refused" in out and "31" in out)
    expect("S3 no write attempted", not wrote_2e(reqs))

    # S4 STATUS, capability absent via short positive reply --------------------------------------
    reqs, rc, out = run("status", 1, base(lmv="short"))
    print("[S4] STATUS no-cap(short):", repr(out), "rc=%s" % rc)
    expect("S4 rc=-1", rc == -1)
    expect("S4 'No xDrive transfer-case function'", "No xDrive transfer-case function" in out)
    expect("S4 no write attempted", not wrote_2e(reqs))

    # S5 SET RWD from AWD, stationary+Park, write sticks -----------------------------------------
    reqs, rc, out = run("set", 0, base(lmv=1, nm=100, speed=0, park=(0, 6)))
    print("[S5] SET RWD ok:", repr(out), "rc=%s" % rc)
    w = wrote_2e(reqs)
    expect("S5 rc=0", rc == 0)
    expect("S5 checked speed 01 0D", sent(reqs, DME, b"\x01\x0d"))
    expect("S5 checked Park 22 DA2E", sent(reqs, EGS, b"\x22\xda\x2e"))
    expect("S5 wrote 2E DBE1 00 (RWD)", len(w) == 1 and w[0][:4] == b"\x2e\xdb\xe1\x00")
    expect("S5 re-read 22 DBE1 (confirm)", len(sent(reqs, DSC, b"\x22\xdb\xe1")) >= 2)
    expect("S5 confirmed RWD-until-ignition", "rear-wheel drive until the next ignition cycle" in out.lower())

    # S6 SET RWD but MOVING -> gated, no write ---------------------------------------------------
    reqs, rc, out = run("set", 0, base(lmv=1, speed=30, park=(0, 6)))
    print("[S6] SET RWD moving:", repr(out), "rc=%s" % rc)
    expect("S6 rc=-1", rc == -1)
    expect("S6 says stationary+Park required", "stationary" in out.lower() and "park" in out.lower())
    expect("S6 NO write (safety)", not wrote_2e(reqs))

    # S7 SET RWD but NOT in Park -> gated, no write ----------------------------------------------
    reqs, rc, out = run("set", 0, base(lmv=1, speed=0, park=(5, 0)))
    print("[S7] SET RWD not-park:", repr(out), "rc=%s" % rc)
    expect("S7 rc=-1", rc == -1)
    expect("S7 says stationary+Park required", "stationary" in out.lower() and "park" in out.lower())
    expect("S7 NO write (safety)", not wrote_2e(reqs))

    # S7b..S7e: the development car's gearbox unit (measured 2026-12-08): P = 00 00, and the engine unit says 04 ----
    reqs, rc, out = run("set", 0, base(lmv=1, nm=100, speed=0, park=(0, 0), sel=4))
    print("[S7b] SET RWD, gearbox 00 00 + engine unit P:", repr(out), "rc=%s" % rc)
    expect("S7b write sent", wrote_2e(reqs))
    expect("S7b asked the engine unit for the selector", sent(reqs, DME, b"\x22\x55\x42"))
    for tag, park, sel in (("S7c gearbox 00 00 but engine unit says D", (0, 0), 5), ("S7d gearbox 00 00, engine unit silent", (0, 0), None),
                           ("S7e N = 02 02", (2, 2), 1), ("S7f R = 01 01", (1, 1), 2), ("S7g D = 03 03", (3, 3), 5)):
        reqs, rc, out = run("set", 0, base(lmv=1, speed=0, park=park, sel=sel))
        print("[%s]" % tag, repr(out), "rc=%s" % rc)
        expect(tag + ": refused", rc == -1 and "park" in out.lower())
        expect(tag + ": NO write (safety)", not wrote_2e(reqs))
    reqs, rc, out = run("set", 0, base(lmv=1, speed=7, park=(0, 0), sel=4))
    expect("S7h rolling in P-reading: NO write (safety)", rc == -1 and not wrote_2e(reqs))

    # S7i / S7j: the DSC answers 'busy' (NRC 21, car 2026-12-08) ----------------------------------
    reqs, rc, out = run("set", 0, base(lmv=1, nm=100, speed=0, park=(0, 6), busy=2))
    print("[S7i] busy twice, then accepted:", repr(out), "rc=%s" % rc)
    expect("S7i confirmed after two busy answers", rc == 0 and "confirmed" in out.lower())
    expect("S7i three write attempts", len(wrote_2e(reqs)) == 3)
    reqs, rc, out = run("set", 0, base(lmv=1, nm=100, speed=0, park=(0, 6), busy=99))
    print("[S7j] always busy:", repr(out), "rc=%s" % rc)
    expect("S7j gives up and names the refusal and the engine", rc == -1 and "nrc 21" in out.lower() and "engine off" in out.lower())
    expect("S7j six write attempts, no more", len(wrote_2e(reqs)) == 6)
    expect("S7j speed + Park confirmed again before every repeat (6 speed reads)", len(sent(reqs, DME, b"\x01\x0d")) >= 6)
    # S7k: busy, and the car starts to roll before the repeat -> no second command (2026-12-21) -----
    reqs, rc, out = run("set", 0, base(lmv=1, nm=100, speed=0, park=(0, 6), busy=99, roll_after_busy=9))
    print("[S7k] busy, then rolling:", repr(out), "rc=%s" % rc)
    expect("S7k exactly ONE write, none after the car moved (safety)", len(wrote_2e(reqs)) == 1)
    expect("S7k rc=-1 and says stationary+Park", rc == -1 and "stationary" in out.lower() and "park" in out.lower())

    # S8 SET AWD when already AWD -> no-op --------------------------------------------------------
    reqs, rc, out = run("set", 1, base(lmv=1))
    print("[S8] SET AWD already:", repr(out), "rc=%s" % rc)
    expect("S8 rc=0", rc == 0)
    expect("S8 says already AWD", "already all-wheel drive" in out.lower())
    expect("S8 NO write", not wrote_2e(reqs))
    expect("S8 NO gating read (short-circuit)", not sent(reqs, EGS, b"\x22\xda\x2e"))

    # S9 SET RWD, gating OK, DSC refuses the write (NRC) -----------------------------------------
    reqs, rc, out = run("set", 0, base(lmv=1, speed=0, park=(0, 6), write_nrc=0x22))
    print("[S9] SET RWD write-NRC:", repr(out), "rc=%s" % rc)
    w = wrote_2e(reqs)
    expect("S9 rc=-1", rc == -1)
    expect("S9 attempted 2E DBE1 00", w and w[0][:4] == b"\x2e\xdb\xe1\x00")
    expect("S9 reports DSC refused NRC 22", "refused" in out.lower() and "22" in out)

    # S10 SET AWD from RWD, 0x78 response-pending then ack, sticks -------------------------------
    reqs, rc, out = run("set", 1, base(lmv=0, speed=0, park=(0, 6), write_pending=True))
    print("[S10] SET AWD pending->ack:", repr(out), "rc=%s" % rc)
    w = wrote_2e(reqs)
    expect("S10 rc=0", rc == 0)
    expect("S10 wrote 2E DBE1 01 (AWD)", w and w[0][:4] == b"\x2e\xdb\xe1\x01")
    expect("S10 confirmed AWD restored", "all-wheel drive restored" in out.lower())

    # S11 SET RWD, write ack'd but state does NOT move -> unconfirmed (~2s) ----------------------
    reqs, rc, out = run("set", 0, base(lmv=1, speed=0, park=(0, 6), write_sticks=False))
    print("[S11] SET RWD unconfirmed:", repr(out), "rc=%s" % rc)
    w = wrote_2e(reqs)
    expect("S11 wrote 2E DBE1 00", w and w[0][:4] == b"\x2e\xdb\xe1\x00")
    expect("S11 reports accepted-but-unconfirmed", "unconfirmed" in out.lower())

    # S12 gateway unavailable --------------------------------------------------------------------
    reqs, rc, out = run("status", 1, base(), use_dead_port=True)
    print("[S12] gateway down:", repr(out), "rc=%s" % rc)
    expect("S12 rc=-1", rc == -1)
    expect("S12 reports gateway unavailable", "gateway unavailable" in out.lower())

    # ---- summary ----
    fails = [n for n, ok in CHECKS if not ok]
    print()
    for n, ok in CHECKS:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n%d checks, %s" % (len(CHECKS), "ALL PASSED" if not fails else "%d FAILED" % len(fails)))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
