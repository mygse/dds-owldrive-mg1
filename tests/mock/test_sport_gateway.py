#!/usr/bin/env python3
"""Mock HSFZ gateway to host-test sport_data (Sport Owl, NO CAR). Serves the engine block 0x4000 (rpm), the five
plain values (boost, torque, two accelerations, oil temperature) and OBD speed / air pressure with raw bytes that
decode to round numbers. Scenarios:
  A  the unit answers several values in one request   -> grouped reads in use, few single requests
  B  the unit refuses that (negative answer)          -> one attempt, then single requests, same values
  C  the unit stays silent on such a request          -> two attempts, then single requests, same values
  D  the unit leaves one value out of the answer      -> one attempt, then single requests; that value stays invalid

Usage: python3 test_sport_gateway.py <sport-test-binary>
Frame = >IH(len,ctrl) + body ; request body = [0xF4, ecu, uds...] ; reply body = [ecu, 0xF4, uds-reply...].
"""
import re, socket, struct, subprocess, sys, threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./sport-test"

p4000 = bytearray(56)
p4000[6:8] = (12000).to_bytes(2, "big")            # rpm 6000
DID = {
    0x4000: bytes(p4000),
    0x4205: (25600).to_bytes(2, "big"),            # 2000 hPa absolute
    0x5717: (4000).to_bytes(2, "big"),             # 400.0 Nm
    0x5532: (4903).to_bytes(2, "big"),             # 4.903 m/s2 -> 500 milli-g
    0x4812: (3138).to_bytes(2, "big"),             # 4.903 m/s2 -> 500 milli-g
    0x5822: bytes([150]),                          # 90 C
    0xF150: bytes([0x0F, 0x26, 0xB4]),
}
OBD = {0x0D: bytes([80]), 0x33: bytes([100])}      # 80 km/h, 1000 hPa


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


def run_once(mode, secs=3):
    """mode: 'ok' | 'refuse' | 'silent' | 'partial'"""
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(20)
    port = srv.getsockname()[1]
    count = {"group": 0, "single": 0}

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(15)
            conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu, uds = req[1], req[2:]
                    rep = None
                    if uds[0] == 0x22 and len(uds) > 3:                 # several identifiers in one request
                        count["group"] += 1
                        ids = [(uds[k] << 8) | uds[k + 1] for k in range(1, len(uds) - 1, 2)]
                        if mode == "silent":
                            conn.sendall(frame(2, req))
                            continue
                        if mode == "refuse" or any(i not in DID for i in ids):
                            rep = bytes([0x7F, 0x22, 0x13])
                        else:
                            if mode == "partial":
                                ids = [i for i in ids if i != 0x4812]
                            rep = bytes([0x62]) + b"".join(i.to_bytes(2, "big") + DID[i] for i in ids)
                    elif uds[0] == 0x22 and len(uds) == 3:
                        did = (uds[1] << 8) | uds[2]
                        if did in (0x4205, 0x5717, 0x5532, 0x4812, 0x5822):
                            count["single"] += 1
                        if did in DID and not (mode == "partial" and did == 0x4812):
                            rep = bytes([0x62, uds[1], uds[2]]) + DID[did]
                    elif uds[0] == 0x01 and len(uds) == 2 and uds[1] in OBD:
                        rep = bytes([0x41, uds[1]]) + OBD[uds[1]]
                    if rep is None:
                        rep = bytes([0x7F, uds[0], 0x31])
                    conn.sendall(frame(2, req))
                    conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    threading.Thread(target=gw, daemon=True).start()
    r = subprocess.run([BIN, "--host", "127.0.0.1", "--port", str(port), "--secs", str(secs)],
                       capture_output=True, text=True, timeout=secs + 16)
    line = (r.stdout or "").strip()
    srv.close()
    print("frame:", line, "| requests:", count)
    if r.stderr.strip():
        print("stderr:", r.stderr.strip())
    kv = {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", line)}
    kv["_group"] = count["group"]; kv["_single"] = count["single"]
    return kv


def values_ok(kv, lat=True):
    ok = (kv.get("connected") == 1 and kv.get("boost_cpsi") == 1450 and kv.get("oilt_C") == 90
          and kv.get("torque_Nm") == 400 and kv.get("rpm") == 6000 and kv.get("hp") == 337
          and kv.get("long_mg") == 500 and kv.get("boost_peak") == 1450 and kv.get("torque_peak") == 400)
    return ok and (not lat or kv.get("lat_mg") == 500)


def main():
    print("== A: several values per request answered ==")
    a = run_once("ok")
    print("== B: refused ==")
    b = run_once("refuse")
    print("== C: silent ==")
    c = run_once("silent", secs=4)
    print("== D: one value left out ==")
    d = run_once("partial")
    allbits = 0b1111111
    checks = [
        ("A values decode", values_ok(a)),
        ("A all seven values valid", a.get("valid") == allbits),
        ("A grouped reads in use", a.get("grouped") == 1 and a["_group"] >= 5),
        ("A single requests only in the first round", a["_single"] <= 5),
        ("B values decode with single requests", values_ok(b)),
        ("B all seven values valid", b.get("valid") == allbits),
        ("B one grouped attempt, then never again", b["_group"] == 1 and b.get("grouped") == 0),
        ("B single requests carry the load", b["_single"] >= 20),
        ("C values decode after a silent unit", values_ok(c)),
        ("C two grouped attempts, then never again", c["_group"] == 2 and c.get("grouped") == 0),
        ("D values decode, lateral left out", values_ok(d, lat=False)),
        ("D lateral value not valid", (d.get("valid", 0) >> 6) & 1 == 0),
        ("D one grouped attempt, then never again", d["_group"] == 1 and d.get("grouped") == 0),
    ]
    fails = [n for n, ok in checks if not ok]
    print()
    for n, ok in checks:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n" + ("ALL CHECKS PASSED" if not fails else f"{len(fails)} CHECK(S) FAILED"))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
