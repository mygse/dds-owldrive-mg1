#!/usr/bin/env python3
"""Mock FLM2 + DME HSFZ gateway to test headlight-worker on the PC (NO CAR).
Mirrors the repo's test_transport.py HSFZ framing: frame = >IH(len,ctrl) + body;
request body = [0xF4, ecu, <uds...>]; reply body = [ecu, 0xF4, <uds-reply...>].

Usage: python3 test_flm2_gateway.py <worker_binary>
Runs the real compiled worker for several commands and checks the UDS it emits,
cross-checked against the documented FLM2 encodings (+5deg = 0x09C4, etc.).
"""
import socket
import struct
import subprocess
import sys
import threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./headlight-worker"

# Mock FLM2 current LWR for the D9FB read: degrees = raw/5 - 40. 2.0deg -> raw=(2+40)*5=210=0x00D2.
FLM2_READ_RAW = 210


def frame(ctrl, body):
    return struct.pack(">IH", len(body), ctrl) + body


def exact(c, n):
    out = b""
    while len(out) < n:
        d = c.recv(n - len(out))
        if not d:
            raise EOFError
        out += d
    return out


def handle(req):
    ecu, uds = req[1], req[2:]
    sid = uds[0]
    if ecu == 0x12 and uds[:2] == bytes([0x01, 0x0D]):          # DME OBD speed -> 0 km/h
        return bytes([0x12, 0xF4, 0x41, 0x0D, 0x00])
    if sid == 0x22 and uds[1:3] == bytes([0xD9, 0xFB]):         # read LWR: ref=1 + pos
        return bytes([ecu, 0xF4, 0x62, 0xD9, 0xFB, 0x01, (FLM2_READ_RAW >> 8) & 0xFF, FLM2_READ_RAW & 0xFF])
    if sid == 0x31 and uds[1:4] == bytes([0x01, 0xA5, 0x4F]):   # move LWR (startRoutine), echo pos
        return bytes([ecu, 0xF4, 0x71, 0x01, 0xA5, 0x4F]) + uds[4:6]
    if sid == 0x31 and uds[1:4] == bytes([0x02, 0xA5, 0x4F]):   # stop routine
        return bytes([ecu, 0xF4, 0x71, 0x02, 0xA5, 0x4F])
    if sid == 0x2E and uds[1:3] == bytes([0xD9, 0xFD]):         # reference/home
        return bytes([ecu, 0xF4, 0x6E, 0xD9, 0xFD])
    return bytes([ecu, 0xF4, 0x7F, sid, 0x31])                  # generic NRC


def run(cmd, value=None, ecu="43"):
    srv = socket.socket()
    srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(6)
    port = srv.getsockname()[1]; reqs = []

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(3)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length); reqs.append(req)
                    conn.sendall(frame(2, req))          # ack
                    conn.sendall(frame(1, handle(req)))  # response
        except Exception:
            pass

    t = threading.Thread(target=gw, daemon=True); t.start()
    args = [BIN, "--host", "127.0.0.1", "--port", str(port), "--ecu", ecu, "--cmd", cmd]
    if value is not None:
        args += ["--value", str(value)]
    r = subprocess.run(args, capture_output=True, text=True, timeout=12)
    t.join(1)
    srv.close()
    return reqs, (r.stdout or "").strip(), r.returncode


def moves(reqs):
    return [q for q in reqs if len(q) >= 8 and q[2] == 0x31 and q[3:6] == bytes([0x01, 0xA5, 0x4F])]


def main():
    print("worker:", BIN)
    failures = 0
    for cmd, val in [("read", None), ("set", 10), ("up", 30), ("reference", None), ("stop", None)]:
        reqs, out, rc = run(cmd, val)
        print(f"\n### cmd={cmd} value={val} rc={rc}")
        for q in reqs:
            print("   req:", q.hex())
        print("   out:", out)
        try:
            if cmd == "read":
                assert any(q[2] == 0x22 and q[3:5] == bytes([0xD9, 0xFB]) for q in reqs), "no 22 D9 FB"
                print("   OK: read sent 22 D9 FB to FLM2")
            if cmd == "set":
                m = moves(reqs); assert m, "no move"
                pos = (m[0][6] << 8) | m[0][7]
                assert pos == 2100, "set 1.0deg expected 0x0834, got 0x%04X" % pos
                print("   OK: set 1.0deg -> pos 0x%04X" % pos)
            if cmd == "up":
                m = moves(reqs); assert m, "no move"
                pos = (m[0][6] << 8) | m[0][7]
                assert pos == 2500, "up 2.0+3.0=5.0deg expected 0x09C4, got 0x%04X" % pos
                print("   OK: up from 2.0 by 3.0 -> 5.0deg -> pos 0x%04X (matches documented +5deg=0x09C4)" % pos)
            if cmd == "reference":
                assert any(q[2] == 0x2E and q[3:6] == bytes([0xD9, 0xFD, 0x02]) for q in reqs), "no 2E D9 FD 02"
                print("   OK: reference sent 2E D9 FD 02 00")
            if cmd == "stop":
                assert any(q[2] == 0x31 and q[3:6] == bytes([0x02, 0xA5, 0x4F]) for q in reqs), "no 31 02 A5 4F"
                print("   OK: stop sent 31 02 A5 4F")
        except AssertionError as e:
            failures += 1
            print("   FAIL:", e)
    print("\n%s" % ("ALL CHECKS PASSED" if not failures else f"{failures} CHECK(S) FAILED"))
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
