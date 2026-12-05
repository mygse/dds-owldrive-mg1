#!/usr/bin/env python3
"""Mock DSC+DME HSFZ gateway to host-test the READ-ONLY xDrive live poller (xdrive_live.c) on the PC (NO CAR).
Serves, from a fixed state, the five channels the poller reads and asserts the decoded frame:
  DSC 22 DBE1 -> mode (0/1) · DSC 22 A155 -> front-axle Nm · DME 01 0C -> rpm · DME 01 0D -> speed ·
  DME 22 F0D0 -> gear (STAT_GANGI at payload offset 18 = reply byte index 21).
Wire = the repo's HSFZ mock: frame = >IH(len,ctrl)+body; request body [0xF4,ecu,uds...]; reply [ecu,0xF4,uds-reply].
Usage: python3 test_xdrive_live_gateway.py <xdrive-live-test-binary>
"""
import socket, struct, subprocess, sys, threading

BIN = sys.argv[1] if len(sys.argv) > 1 else "./xdrive-live-test"
DSC, DME = 0x29, 0x12

# reference state == a reference state (AWD, 300 Nm front, 1736 rpm, 88 km/h, gear 7)
ST = dict(lmv=1, nm=300, rpm=1736, speed=88, gear=7)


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


def handle(req):
    ecu, uds = req[1], bytes(req[2:])
    sid = uds[0] if uds else 0
    if ecu == DSC:
        if uds[:3] == b"\x22\xdb\xe1":
            return [bytes([0x62, 0xdb, 0xe1, 1 if ST["lmv"] else 0])]
        if uds[:3] == b"\x22\xa1\x55":
            nm = int(ST["nm"]); return [bytes([0x62, 0xa1, 0x55, (nm >> 8) & 0xFF, nm & 0xFF])]
    elif ecu == 0x19 and ST.get("lmv_ecu"):                    # transfer-case ECU: 22 DB32 LMV_MOMENT
        if uds[:3] == b"\x22\xdb\x32":
            raw = int(ST["lmv_nm"]) * 4                        # STAT_ISTMOMENT_WERT s16, /4 Nm
            return [bytes([0x62, 0xdb, 0x32, (raw >> 8) & 0xFF, raw & 0xFF, 0, 0, 0, 0, 0, 0])]
    elif ecu == 0x18 and ST.get("egs"):                        # gearbox: 22 DA2A input / output shaft rpm
        if uds[:3] == b"\x22\xda\x2a":
            i_, o_ = ST["egs"]; return [bytes([0x62, 0xda, 0x2a, (i_ >> 8) & 0xFF, i_ & 0xFF, (o_ >> 8) & 0xFF, o_ & 0xFF])]
    elif ecu == DME:
        if uds[:2] == b"\x01\x0c":
            v = int(ST["rpm"]) * 4; return [bytes([0x41, 0x0c, (v >> 8) & 0xFF, v & 0xFF])]  # rpm=(A*256+B)/4
        if uds[:2] == b"\x01\x0d":
            return [bytes([0x41, 0x0d, int(ST["speed"]) & 0xFF])]
        if uds[:3] == b"\x22\x57\x17":                        # engine torque, s16 deci-Nm
            v = int(ST.get("eng", 200)) * 10; return [bytes([0x62, 0x57, 0x17, (v >> 8) & 0xFF, v & 0xFF])]
        if uds[:3] == b"\x22\x56\x4f":
            # GANG_INTERN: one byte (2026-12-05; the old 22 F0D0 was a test-routine id, never answered on the car)
            return [bytes([0x62, 0x56, 0x4f, int(ST["gear"]) & 0xFF])]
    return [nrc(sid)]


def serve(secs):
    srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(1); srv.settimeout(secs + 5)
    port = srv.getsockname()[1]

    def gw():
        try:
            conn, _ = srv.accept(); conn.settimeout(secs + 5)
            with conn:
                while True:
                    h = conn.recv(1)
                    if not h:
                        break
                    length, _ctrl = struct.unpack(">IH", h + exact(conn, 5))
                    req = exact(conn, length)
                    ecu = req[1]
                    conn.sendall(frame(2, req))
                    for rep in handle(req):
                        conn.sendall(frame(1, bytes([ecu, 0xF4]) + rep))
        except Exception:
            pass

    threading.Thread(target=gw, daemon=True).start()
    r = subprocess.run([BIN, "--host", "127.0.0.1", "--port", str(port), "--secs", str(secs)],
                       capture_output=True, text=True, timeout=secs + 15)
    srv.close()
    return (r.stdout or "").strip()


def main():
    # scenario 2 first: the transfer-case ECU answers -> its torque wins over the DSC value
    ST["lmv_ecu"] = True; ST["lmv_nm"] = 67
    out2 = serve(3)
    # scenario 3: the gearbox reports shaft speeds 2106 / 1000 -> measured ratio 2.106 = 3rd gear, wins over the DME gear (7)
    ST["egs"] = (2106, 1000)
    out3 = serve(3)
    ST["egs"] = None
    lmv_ok = "front_nm=67" in out2.replace("\n", " ")
    ST["lmv_ecu"] = False
    out = serve(3)
    print("out:", repr(out), "| with LMV:", repr(out2))
    d = {}
    for tok in out.replace("\n", " ").split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            try: d[k] = int(v)
            except ValueError: d[k] = v
    checks = []
    def expect(n, c): checks.append((n, bool(c)))
    expect("connected", d.get("connected") == 1)
    expect("mode AWD(1)", d.get("mode") == 1)
    expect("front_nm 300 (DSC fallback when the LMV does not answer)", d.get("front_nm") == 300)
    expect("front_nm 67 from LMV 22 DB32 (primary)", lmv_ok)
    expect("rpm 1736", d.get("rpm") == 1736)
    expect("speed_kph 88", d.get("speed_kph") == 88)
    expect("gear 7", d.get("gear") == 7)
    expect("valid all 6 bits (63)", d.get("valid") == 63)
    # engine 200 Nm in 7th (0.839) -> 167 Nm into the transfer case
    expect("total 167 Nm", d.get("total") == 167)
    expect("DSC front 300 > half -> shown 83, rear 84, 50 %", d.get("show") == 83 and d.get("rear") == 84 and d.get("pct") == 50)
    d2 = dict(t.split("=", 1) for t in out2.replace("\n", " ").split() if "=" in t)
    expect("LMV front 67 of 167 -> rear 100, 40 %", d2.get("show") == "67" and d2.get("rear") == "100" and d2.get("pct") == "40")
    expect("split / ratio self-test", d.get("split_selftest") == 0)
    expect("no gearbox speeds -> ratio from the DME gear table (src 2, 0.839)", d.get("ratio") == 839 and d.get("src") == 2)
    d3 = dict(t.split("=", 1) for t in out3.replace("\n", " ").split() if "=" in t)
    expect("gearbox speeds -> measured ratio 2.106 (src 1), gear shown 3", d3.get("ratio") == "2106" and d3.get("src") == "1" and d3.get("gear") == "3")
    expect("measured ratio: total 421, front 67, rear 354, 15 %", d3.get("total") == "421" and d3.get("show") == "67" and d3.get("rear") == "354" and d3.get("pct") == "15")
    fails = [n for n, ok in checks if not ok]
    print()
    for n, ok in checks:
        print(("  OK   " if ok else "  FAIL ") + n)
    print("\n%d checks, %s" % (len(checks), "ALL PASSED" if not fails else "%d FAILED" % len(fails)))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
