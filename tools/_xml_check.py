#!/usr/bin/env python3
"""Offline consistency check for a plugin RHMI XML: well-formed, every component model= resolves to a
declared model, every declared model has a home (placed in some component), every button/entryButton
action= resolves to a declared <actions> entry, and every positioned label fits the 1280x480 panel.
Does NOT verify rendering/navigation (car-only) — it catches typos/dangling refs/out-of-bounds offsets."""
import sys, os, xml.etree.ElementTree as ET

# Panel bounds. NBT-Evo native canvas = 1440x540 (the project notes; the user's Nav Professional head unit); the legacy
# 1280x480 logical canvas is still selectable via NBT_RES=1280x480 for any un-migrated app. The out-of-bounds check
# below is against the full panel W x H; a component's x+w must be <= W and y+h must be <= H.
def _wh():
    s = os.environ.get('NBT_RES', '1440x540').lower()
    try:
        w, h = (int(x) for x in s.split('x')); return w, h
    except Exception:
        return 1440, 540
W, H = _wh()
# Usable app area, from issue #56: iDrive's fixed-width LEFT nav strip makes the usable width ~1196 at 1280 (~0.934*W;
# BoostDeck right edge ~1196 works; beyond that clips). Leave left + bottom margins. Scaled to the chosen resolution.
X_MIN, X_MAX, Y_MAX = 24, int(round(W * 1196 / 1280)), int(round(H * 470 / 480))
fails = 0
def bad(m):
    global fails; fails += 1; print("  FAIL", m)

for path in sys.argv[1:]:
    print("==", path, "==")
    try:
        root = ET.parse(path).getroot()
    except Exception as e:
        bad("not well-formed: %s" % e); continue

    declared = set()
    for m in root.iter():
        if m.tag in ("raDataModel", "imageIdModel") and m.get("id"):
            declared.add(m.get("id"))
    action_ids = set()
    for a in root.iter("actions"):
        for c in a:
            if c.get("id"): action_ids.add(c.get("id"))

    used_models, used_actions, homed = set(), set(), set()
    for c in root.iter():
        if c.tag in ("label", "image", "button") and c.get("model"):
            used_models.add(c.get("model")); homed.add(c.get("model"))
        if c.tag in ("button", "entryButton") and c.get("action"):
            used_actions.add(c.get("action"))
        if c.tag in ("button",) and c.get("imageModel"):
            homed.add(c.get("imageModel"))
        # positioned component bounds
        props = c.find("properties")
        if props is not None and c.tag in ("label", "image"):
            p = {int(q.get("id")): int(q.get("value")) for q in props.findall("property") if q.get("id","").isdigit() and q.get("value","").lstrip("-").isdigit()}
            if 20 in p and 9 in p and p[20] + p[9] > W: bad("%s id=%s x+w=%d > %d" % (c.tag, c.get("id"), p[20]+p[9], W))
            if 21 in p and 10 in p and p[21] + p[10] > H: bad("%s id=%s y+h=%d > %d" % (c.tag, c.get("id"), p[21]+p[10], H))

    for m in sorted(used_models - declared): bad("component uses model=%s with no raDataModel/imageIdModel declaration" % m)
    for a in sorted(used_actions - action_ids): bad("button/entryButton action=%s with no <actions> entry" % a)
    for x in sorted(action_ids & declared):      # issue 1, 2026-12-12: such an action is never called by the HMI
        bad("id %s is used by an action AND by a data model" % x)
    for m in sorted(declared - homed): bad("declared model %s is never placed in a component (no home)" % m)
    print("  declared=%d  used=%d  actions=%d" % (len(declared), len(used_models), len(action_ids)))

print("\n" + ("ALL XML CHECKS PASSED" if not fails else "%d XML CHECK(S) FAILED" % fails))
sys.exit(1 if fails else 0)
