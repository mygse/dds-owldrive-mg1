#!/bin/bash
# Professional ARM/QNX build of the NBT-Evo app suite with the REAL QNX SDP 6.5 toolchain (qcc) --
# the same compiler BMW used, so output is ABI-exact (not a clang approximation). No header shim (real
# QNX headers), no soname-only stubs, no soft-FP workarounds (real libgcc).
#
# IMPORTANT: the 32-bit QNX host tools CANNOT read files on the drvfs /mnt/c mount (they stat() huge
# Windows inode numbers -> EOVERFLOW "Value too large for defined data type"). So we SYNC the small
# source set to the WSL-native filesystem ($NATIVE), compile there, and copy each .so back to /mnt/c.
#
#   Usage:  bash build/build.sh            # build every app
#           bash build/build.sh HealthOwl # build one app
#   Language: OWL_LANG=tr|ru bash build/build.sh [app..]   first makes the localised source copy (build/lang_build.py, which
#           refuses a wrong table), builds from it and writes to build/<App>/out/<lang>/; English = as always, from build/src.
set -u
mount -t drvfs C: /mnt/c 2>/dev/null
A=/path/to/the/project
NATIVE="${QNX_BUILD_DIR:-/opt/qnxbuild}"
export QNX_HOST="${QNX_HOST:-/opt/qnx650/host/linux/x86}"
export QNX_TARGET="${QNX_TARGET:-/opt/qnx650/target/qnx6}"
export QNX_CONFIGURATION="${QNX_CONFIGURATION:-/etc/qnx}"
export PATH="$QNX_HOST/usr/bin:$PATH"
VARIANT="${QNX_VARIANT:-4.4.2,gcc_ntoarmv7le}"
RE="${RE:-llvm-readelf-18}"

# ---- language (default English: nothing below changes) ----
S=$A/build; LANG_OUT=""; LDEF=""; NOTEXT=" Calibration diagbridge lightworker "      # programs without a translated text: the English file serves every language
. "$A/build/fs/fs_lang.sh"
if [ "$FS_LANG" != en ]; then
  python3 "$A/build/gen_fs_versions.py" && python3 "$A/build/lang_build.py" "$FS_LANG" --quiet || { echo "no $FS_LANG build"; exit 1; }
  S=$A/build/lang_out/$FS_LANG; LANG_OUT=/$FS_LANG; LDEF=$FS_DEF; NATIVE=$NATIVE/$FS_LANG
fi

# ---- sync the (small) source set to the native FS (refreshes every run) ----
mkdir -p "$NATIVE/src" "$NATIVE/isrc" "$NATIVE/sdk" "$NATIVE/fw" "$NATIVE/out"
cp -f "$S/src/"*.c "$S/src/"*.cpp "$S/src/"*.h "$NATIVE/src/" 2>/dev/null
cp -f "$S/fs/fs_state.h" "$S/fs/fs_draw.h" "$NATIVE/src/" 2>/dev/null   # V2 state layout for the FS plugins
mkdir -p "$NATIVE/src/most"; cp -f "$A/build/src/most/"*.c "$A/build/src/most/"*.h "$NATIVE/src/most/" 2>/dev/null
cp -f "$A/refs/ID6_apps_prerelease/source/native/src/"*.h "$NATIVE/isrc/" 2>/dev/null
cp -f "$A/refs/ID6_apps_prerelease/source/native/sdk/"*.h "$NATIVE/sdk/" 2>/dev/null
cp -f "$A/work/hu_libs/libAppFramework.A.so" "$A/work/hu_libs/libCoreFramework.A.so" "$NATIVE/fw/" 2>/dev/null
BSRC="$NATIVE/src"; ISRC="$NATIVE/isrc"; SDK="$NATIVE/sdk"; FW="$NATIVE/fw"
# PIC libgcc.a (has __aeabi_idiv/idivmod): linked in statically so each .so is self-contained on the car.
LIBGCC="${QNX_LIBGCC:-$QNX_HOST/usr/lib/gcc/arm-unknown-nto-qnx6.5.0eabi/4.4.2/pic/libgcc.a}"

CC()  { qcc -V"$VARIANT"       -Wc,-std=gnu99             "$@"; }
CXX() { qcc -V"${VARIANT}_gpp" -lang-c++ -Wc,-std=gnu++98 "$@"; }
COMMON="-O2 -fPIC -fvisibility=hidden $LDEF"           # hide everything; only pluginAppInfo is marked default
CXXF="-fno-exceptions -fvisibility-inlines-hidden"

# app -> cpp | C sources
app_sources() {
  case "$1" in
    HealthOwl)    CPP=libHealthOwl.cpp;    CS="hsfz_core.c health_data.c health_clear.c health_app.c";;   # package 34: clearing faults
    TuningOwl)    CPP=libTuningOwl.cpp;    CS="hsfz_core.c owl_values.c owl_read.c tuning_data.c gauge_prefs.c";;   # shared reader (package 29); tuning_data.c = DID probe only
    EngineDeck)    CPP=libEngineDeck.cpp;    CS="hsfz_core.c engine_data.c";;
    TrackDeck)     CPP=libTrackDeck.cpp;     CS="hsfz_core.c trackdeck_data.c gauge_prefs.c";;
    EcoDeck)       CPP=libEcoDeck.cpp;       CS="hsfz_core.c eco_data.c";;
    SignalScout)   CPP=libSignalScout.cpp;   CS="hsfz_core.c signal_scout.c";;
    TyreDeck)      CPP=libTyreDeck.cpp;      CS="hsfz_core.c tyre_data.c";;
    XDriveOwl) CPP=libXDriveOwl.cpp; CS="hsfz_core.c xdrive_g30.c xdrive_live.c";;
    ExhaustOwl)   CPP=libExhaustOwl.cpp;   CS="hsfz_core.c exhaust_flap.c";;
    MHDMapSwitch)  CPP=libMHDMapSwitch.cpp;  CS="hsfz_core.c mhd_map.c";;
    LaunchOwl)    CPP=libLaunchOwl.cpp;    CS="hsfz_core.c launch_data.c launch_timer.c";;
    EngineOwl)    CPP=libEngineOwl.cpp;    CS="hsfz_core.c engine_data.c engine_dial_render.c engine_dial_tables.c gauge_prefs.c";;
    TrackOwl)     CPP=libTrackOwl.cpp;     CS="hsfz_core.c owl_values.c owl_read.c trackowl_k_rows.c gauge_prefs.c";;   # design K (2026-12-20), shared reader
    SportOwl)     CPP=libSportOwl.cpp;     CS="hsfz_core.c sport_data.c";;
    # V2 full-screen line (the project notes): same data layers as the pilot + fs_session.h; needs fsrender beside it
    SportOwlFS)   CPP=libSportOwlFS.cpp;   CS="hsfz_core.c sport_data.c";;
    HealthOwlFS)  CPP=libHealthOwlFS.cpp;  CS="hsfz_core.c health_data.c health_clear.c health_app.c";;
    TuningOwlFS)  CPP=libTuningOwlFS.cpp;  CS="hsfz_core.c owl_values.c owl_read.c tuning_data.c gauge_prefs.c";;   # shared reader (package 29); tuning_data.c = DID probe only
    XDriveOwlFS)      CPP=libXDriveOwlFS.cpp;      CS="hsfz_core.c xdrive_live.c xdrive_g30.c";;
    TrackOwlFS)   CPP=libTrackOwlFS.cpp;   CS="hsfz_core.c trackdeck_data.c trackdial_render.c trackdial_tables.c gauge_prefs.c";;
    EngineOwlFS)  CPP=libEngineOwlFS.cpp;  CS="hsfz_core.c engine_data.c engine_dial_render.c engine_dial_tables.c gauge_prefs.c";;
    DynoOwlFS)    CPP=libDynoOwlFS.cpp;    CS="hsfz_core.c owl_values.c owl_read.c dyno_rec.c dyno_app.c";;   # 2026-12-21: replaces EngineOwlFS (slot 136); dyno_app.c = page / key logic
    LightOwlFS)   CPP=libLightOwlFS.cpp;   CS="hsfz_core.c light_app.c";;   # 2026-12-25: headlight test app (slot 137); all diagnostics in the separate program lightworker
    Calibration)   CPP=libCalibration.cpp;   CS="";;
    TapeProbe)     CPP=libTapeProbe.cpp;     CS="";;   # emulator-only test plugin, never staged or shipped
    TouchProbe)    CPP=libTouchProbe.cpp;    CS="";;   # emulator-only (Light Owl touch study), never staged or shipped
    PauseProbe)    CPP=libPauseProbe.cpp;    CS="";;   # emulator-only (package 34 page / touch study), never staged or shipped
    LayoutProbe)   CPP=libLayoutProbe.cpp;   CS="";;   # dev-only (emulator), not in ALL
    HeadlightAim)  CPP=libHeadlightAim.cpp;  CS="hsfz_core.c headlight_hsfz.c";;
    *) echo "unknown app: $1" >&2; return 1;;
  esac
}

build_app() {
  local app="$1"; app_sources "$app" || return 1
  local nout="$NATIVE/out/$app"; mkdir -p "$nout"
  local objs="" c o
  for c in $CS; do
    o="$nout/${c%.c}.o"
    CC $COMMON -I"$BSRC" -c "$BSRC/$c" -o "$o" || { echo "[$app] CC $c FAILED"; return 1; }
    objs="$objs $o"
  done
  CXX $COMMON $CXXF -I"$BSRC" -I"$ISRC" -I"$SDK" -c "$BSRC/$CPP" -o "$nout/${CPP%.cpp}.o" \
    || { echo "[$app] CXX $CPP FAILED"; return 1; }
  CXX $COMMON -shared -Wl,--exclude-libs,ALL -Wl,--allow-shlib-undefined -Wl,-soname,lib$app.so \
    -o "$nout/lib$app.so" "$nout/${CPP%.cpp}.o" $objs \
    "$FW/libAppFramework.A.so" "$FW/libCoreFramework.A.so" -lm -lsocket "$LIBGCC" \
    || { echo "[$app] LINK FAILED"; return 1; }
  mkdir -p "$A/build/$app/out$LANG_OUT"
  cp -f "$nout/lib$app.so" "$A/build/$app/out$LANG_OUT/lib$app.so"    # back to the project tree for packaging
  local sz ae exp
  sz=$(stat -c %s "$nout/lib$app.so")
  ae=$($RE --dyn-syms "$nout/lib$app.so" 2>/dev/null | awk '$7=="UND" && $8 ~ /__aeabi/' | wc -l)
  exp=$($RE --dyn-syms "$nout/lib$app.so" 2>/dev/null | awk '$7!="UND" && $8!="" && $8!="Name"{print $8}' | grep -vE '__bss_start|_edata|_end' | tr '\n' ',' | sed 's/,$//')
  printf "[%-13s] OK  %7s B   aeabi=%s  exports=%s\n" "$app" "$sz" "$ae" "${exp:-NONE}"
}

# The cable-free diagnostic bridge (the project notes): a standalone QNX executable shipped beside every plugin.
# Linked like the upstream workers (dlopen + pthreads live in QNX libc; libsocket is needed by the DSI
# service-broker library, which uses it without listing it).
build_bridge() {
  local nout="$NATIVE/out/diagbridge"; mkdir -p "$nout"
  CC -O2 -Wall -Wextra -I"$BSRC" -I"$BSRC/most"      "$BSRC/diagbridge.c" "$BSRC/most/most_link.c" "$BSRC/most/dsi_client.c" "$BSRC/most/most_proto.c" "$BSRC/most/dsi_bind.c"      -lm -lsocket -o "$nout/diagbridge" || { echo "[diagbridge] BUILD FAILED"; return 1; }
  mkdir -p "$A/build/diagbridge/out"
  cp -f "$nout/diagbridge" "$A/build/diagbridge/out/diagbridge"
  # emulator-only variant with synthetic ECU data (never staged for the car; see diagbridge.c DIAGBRIDGE_DEMO)
  CC -O2 -DDIAGBRIDGE_DEMO -I"$BSRC" -I"$BSRC/most"      "$BSRC/diagbridge.c" "$BSRC/light_sim.c" "$BSRC/most/most_link.c" "$BSRC/most/dsi_client.c" "$BSRC/most/most_proto.c" "$BSRC/most/dsi_bind.c"      -lm -lsocket -o "$nout/diagbridge-demo" 2>/dev/null && cp -f "$nout/diagbridge-demo" "$A/build/diagbridge/out/diagbridge-demo"
  printf "[%-13s] OK  %7s B   needed=%s
" diagbridge "$(stat -c %s "$nout/diagbridge")"     "$($RE -d "$nout/diagbridge" 2>/dev/null | awk '/NEEDED/{print $NF}' | tr '
' ' ')"
}

# Light Owl's diagnostics program (2026-12-25): lamp commands, standstill guard, timers. Ships beside libLightOwlFS.so only.
build_lightworker() {
  local nout="$NATIVE/out/lightworker"; mkdir -p "$nout"
  CC -O2 -Wall -Wextra -I"$BSRC" "$BSRC/light_worker_main.c" "$BSRC/light_core.c" "$BSRC/hsfz_core.c" -lm -lsocket -o "$nout/lightworker" || { echo "[lightworker] BUILD FAILED"; return 1; }
  mkdir -p "$A/build/lightworker/out"; cp -f "$nout/lightworker" "$A/build/lightworker/out/lightworker"
  printf "[%-13s] OK  %7s B   needed=%s\n" lightworker "$(stat -c %s "$nout/lightworker")" "$($RE -d "$nout/lightworker" 2>/dev/null | awk '/NEEDED/{print $NF}' | tr '\n' ' ')"
}

# The V2 full-screen renderer (the project notes): a standalone QNX executable that owns a QNX Screen window and draws
# the six approved screens. Sources in build/fs (fs_render_main.c is generated by build/fs/port_renderer.py).
# libscreen.so.1 comes from the head-unit system dump (link input only; the car provides it at run time).
# Language of the drawing program: environment variable OWL_LANG = en (default) | tr | ru. English goes to build/fs/out/fsrender
# as always, the others to build/fs/out/tr/fsrender and build/fs/out/ru/fsrender.
build_fsrender() {
  local FS_LANG FS_DEF FS_FONT FS_SUF; . "$A/build/fs/fs_lang.sh"
  local dest="$A/build/fs/out"; [ -z "$FS_SUF" ] || dest="$dest/$FS_LANG"
  local nout="$NATIVE/out/fsrender$FS_SUF" fs="$NATIVE/fs" link="$NATIVE/link"; mkdir -p "$nout" "$fs" "$link"
  python3 "$A/build/gen_fs_versions.py" || return 1      # per-app version labels from deploy/versions.json
  cp -f "$S/fs/"*.c "$S/fs/"*.h "$fs/" 2>/dev/null
  cp -f "$A/work/ext/idrive6-full/nbtevo-system-dump/sda0/lib/libscreen.so.1" "$link/libscreen.so" 2>/dev/null
  [ -f "$link/libscreen.so" ] || { echo "[fsrender] missing libscreen.so.1 link input"; return 1; }
  CC -D_QNX_SOURCE $FS_DEF -O2 -I"$fs" "$fs/fs_render_main.c" "$fs/fs_screens.c" "$fs/fs_light.c" "$fs/fs_health.c" "$fs/fs_draw.c" "$fs/$FS_FONT" \
     "$fs/fs_img_xdrive.c" "$fs/fs_img_logo.c" "$fs/fs_layer_manager.c" -L"$link" -lscreen -lsocket -Wl,--allow-shlib-undefined \
     -o "$nout/fsrender" || { echo "[fsrender] BUILD FAILED"; return 1; }
  mkdir -p "$dest"; cp -f "$nout/fsrender" "$dest/fsrender"
  printf "[%-13s] OK  %7s B   needed=%s\n" "fsrender$FS_SUF" "$(stat -c %s "$nout/fsrender")" \
    "$($RE -d "$nout/fsrender" 2>/dev/null | awk '/NEEDED/{print $NF}' | tr '\n' ' ')"
}

# 2026-11-30: EngineDeck TrackDeck EcoDeck SignalScout TyreDeck MHDMapSwitch are ARCHIVED (the project notes 13); still buildable by name.
ALL="HealthOwl TuningOwl XDriveOwl ExhaustOwl LaunchOwl TrackOwl SportOwl Calibration HeadlightAim"   # EngineOwl (retired 2026-12-04) is still buildable by name
# V2 full-screen line (the project notes); built with `build.sh $FS fsrender`
FS="TuningOwlFS HealthOwlFS XDriveOwlFS SportOwlFS TrackOwlFS DynoOwlFS LightOwlFS lightworker"   # 2026-12-21: DynoOwlFS replaces EngineOwlFS (still buildable by name)
echo "QNX_HOST=$QNX_HOST  NATIVE=$NATIVE"
qcc -V >/dev/null 2>&1 || { echo "qcc not found/licensed -- check QNX_HOST/PATH + license"; exit 1; }
rc=0
for app in ${@:-$ALL diagbridge}; do
  if [ -n "$LANG_OUT" ] && [ "${NOTEXT/ $app /}" != "$NOTEXT" ]; then printf "[%-13s] no translated text: use the English file\n" "$app"
  elif [ "$app" = diagbridge ]; then build_bridge || rc=1
  elif [ "$app" = fsrender ]; then build_fsrender || rc=1
  elif [ "$app" = lightworker ]; then build_lightworker || rc=1
  else build_app "$app" || rc=1; fi
done
echo "build.sh done (rc=$rc)"
exit $rc
