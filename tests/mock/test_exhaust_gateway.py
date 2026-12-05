#!/usr/bin/env python3
"""Mock DME HSFZ gateway to host-test the Exhaust Flap worker (exhaust_flap.c) on the PC (NO CAR).
Verifies, byte-exact, that the OEM IOControl 2F 60 FD goes out per mode and ack/NRC/gateway-down handling:
  AUTO   -> 2F 60 FD 00
  OPEN   -> 2F 60 FD 03 14 FE
  CLOSED -> 2F 60 FD 03 23 28
  positive ack prefix 6F 60 FD; NRC 7F 2F xx; 0x78 response-pending then ack.
Wire (same as the repo's other mocks): frame = >IH(len,ctrl) + body.
  request body = [0xF4, ecu, uds...]   reply body = [ecu, 0xF4, uds-reply...]
Usage: python3 test_exhaust_gateway.py <exhaust-test-binary>
"""
import socket, struct, subprocess, sys, threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./exhaust-test"
DME = 0x12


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
    ecu, uds = req[1], bytes(req[2:])
    sid = uds[0] if uds else 0
    if ecu == DME and uds[:3] == b"\x2f\x60\xfd":
        if st.get("nrc") is not None:
            return [nrc(0x2f, st["nrc"])]
        reps = []
        if st.get("pending"):
            reps.append(nrc(0x2f, 0x78))        # response pending; worker must keep waiting
        reps.append(bytes([0x6f, 0x60, 0xfd]))  # positive ack
        return reps
    return [nrc(sid)]


def run(mode, st, use_dead_port=False):
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(8)
    port = srv.getsockname()[1]
    if use_dead_port:
        srv.close()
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
                    conn.sendall(frame(2, req))
                    for rep in handle(req, st):
                        conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    if not use_dead_port:
        threading.Thread(target=gw, daemon=True).start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--mode", mode]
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


def sent(reqs, ecu, pfx):
    p = bytes(pfx)
    return [bytes(q[2:]) for q in reqs if q[1] == ecu and bytes(q[2:2 + len(p)]) == p]


CHECKS = []


def expect(name, cond):
    CHECKS.append((name, bool(cond)))


def main():
    print("worker:", BIN)

    reqs, rc, out = run("auto", {})
    w = sent(reqs, DME, b"\x2f\x60\xfd")
    print("[E1] AUTO:", repr(out), "rc=%s" % rc)
    expect("E1 rc=0", rc == 0)
    expect("E1 sent exactly 2F 60 FD 00", len(w) == 1 and w[0] == b"\x2f\x60\xfd\x00")
    expect("E1 says auto", "auto" in out.lower())

    reqs, rc, out = run("open", {})
    w = sent(reqs, DME, b"\x2f\x60\xfd")
    print("[E2] OPEN:", repr(out), "rc=%s" % rc)
    expect("E2 rc=0", rc == 0)
    expect("E2 sent exactly 2F 60 FD 03 14 FE", len(w) == 1 and w[0] == b"\x2f\x60\xfd\x03\x14\xfe")
    expect("E2 says open", "open" in out.lower())

    reqs, rc, out = run("closed", {})
    w = sent(reqs, DME, b"\x2f\x60\xfd")
    print("[E3] CLOSED:", repr(out), "rc=%s" % rc)
    expect("E3 rc=0", rc == 0)
    expect("E3 sent exactly 2F 60 FD 03 23 28", len(w) == 1 and w[0] == b"\x2f\x60\xfd\x03\x23\x28")
    expect("E3 says closed", "closed" in out.lower())

    reqs, rc, out = run("open", {"nrc": 0x22})
    print("[E4] NRC:", repr(out), "rc=%s" % rc)
    expect("E4 rc=-1", rc == -1)
    expect("E4 reports refused NRC 22", "refused" in out.lower() and "22" in out)

    reqs, rc, out = run("closed", {"pending": True})
    w = sent(reqs, DME, b"\x2f\x60\xfd")
    print("[E5] pending->ack:", repr(out), "rc=%s" % rc)
    expect("E5 rc=0", rc == 0)
    expect("E5 sent closed bytes", bool(w) and w[0] == b"\x2f\x60\xfd\x03\x23\x28")
    expect("E5 confirmed closed", "closed" in out.lower())

    reqs, rc, out = run("auto", {}, use_dead_port=True)
    print("[E6] gw down:", repr(out), "rc=%s" % rc)
    expect("E6 rc=-1", rc == -1)
    expect("E6 reports gateway unavailable", "gateway unavailable" in out.lower())

    fails = [n for n, ok in CHECKS if not ok]
    print()
    for n, ok in CHECKS:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n%d checks, %s" % (len(CHECKS), "ALL PASSED" if not fails else "%d FAILED" % len(fails)))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
